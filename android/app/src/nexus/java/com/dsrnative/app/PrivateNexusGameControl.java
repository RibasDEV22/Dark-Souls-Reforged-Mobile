package com.dsrnative.app;

import android.content.Context;
import android.os.Handler;
import android.os.HandlerThread;
import com.dsrnative.nexus.NativeNode;
import org.json.JSONObject;
import java.util.Arrays;
import java.util.Base64;
import java.util.Locale;
import java.util.LinkedHashMap;
import java.util.Map;
import java.util.ArrayList;
import java.util.concurrent.atomic.AtomicBoolean;

/** Multi-peer game transport on the existing authenticated lobby socket.
 * Control state belongs to the main handler; native identity signing is posted
 * to the process node worker. Link I/O belongs to the peer worker. */
final class PrivateNexusGameControl implements NexusGameControl {
    private static final long SECOND=1_000_000_000L;
    private static final String PINNED_NETWORK=BuildConfig.NEXUS_NETWORK_ID.toLowerCase(Locale.ROOT);
    private static String activeNetwork;
    private static Handler nodeWorker;
    private static volatile NexusRuntime runtime;

    private static synchronized boolean startNode(Context context,String network){
        if(nodeWorker!=null)return network.equals(activeNetwork);
        HandlerThread thread=new HandlerThread("DSRM-Nexus-Node");
        thread.start();
        nodeWorker=new Handler(thread.getLooper());
        activeNetwork=network;
        if(!nodeWorker.post(()->{
            NexusRuntime node=new NexusRuntime(context.getApplicationContext(),nodeWorker,
                    state->android.util.Log.i("DSRNative","Nexus node: "+state));
            runtime=node;
            node.start(network);
        })){
            thread.quitSafely();nodeWorker=null;activeNetwork=null;return false;
        }
        return true;
    }
    private final Context context;
    private final Handler main;
    private final Sender sender;
    private final Runnable timer=this::tick;
    private final Map<String,Pair> pairs=new LinkedHashMap<>();
    private String room,self,network;
    private boolean host,multi,rotation;
    private MultiplayerPeers peers;
    private NexusRuntime.Identity identity;
    private int identityPhase,proofRevision; // 0 idle, 1 challenge, 2 signing, 3 result, 4 verified
    private long identityStarted,proofSent,proofUntil,identityRetry,epoch;

    private static final class Pair {
        final String peer,generation;
        final int port;
        long retryAt;
        Attempt attempt,candidate,retiring;
        long rotateRetry;
        Pair(String peer,String generation,int port){this.peer=peer;this.generation=generation;this.port=port;}
    }
    private static final class Attempt {
        final AtomicBoolean allowed=new AtomicBoolean(true);
        final NexusRuntime.Identity identity;
        final long started=System.nanoTime();
        int phase,approved,requested; // 3 offer, 4 active, 5 waiting identity refresh, 8 renewal
        long offered;
        String nonce,pair,replaces;
        int port;
        NexusPeerExchange exchange;
        NexusRenewableLease lease;
        Attempt(NexusRuntime.Identity identity){this.identity=identity;}
    }
    PrivateNexusGameControl(Context context,Handler main,Sender sender){
        this.context=context.getApplicationContext();this.main=main;this.sender=sender;
    }
    @Override public String enrollmentStatus(){
        NexusRuntime node=runtime;
        return network==null?"aguardando configuração do servidor":node==null?"iniciando SDK":node.enrollmentStatus();
    }
    @Override public boolean configureNetwork(String advertised){
        String supplied=advertised==null?"":advertised.toLowerCase(Locale.ROOT);
        String chosen=supplied.isEmpty()?PINNED_NETWORK:supplied;
        if(!chosen.matches("[0-9a-f]{16}")||chosen.equals("0000000000000000")||
           (!PINNED_NETWORK.isEmpty()&&!PINNED_NETWORK.equals(chosen))||!startNode(context,chosen)){
            reset();network=null;return false;
        }
        network=chosen;return true;
    }
    @Override public void update(String room,String self,Map<String,String> desired,boolean host,MultiplayerPeers peers,boolean multi,boolean rotation){
        boolean changed=!room.equals(this.room)||!self.equals(this.self)||this.peers!=peers||this.host!=host||this.multi!=multi||this.rotation!=rotation;
        if(changed){
            reset();this.room=room;this.self=self;this.peers=peers;this.host=host;this.multi=multi;this.rotation=rotation;
        }
        for(Pair p:new ArrayList<>(pairs.values())){
            if(!p.generation.equals(desired.get(p.peer))){
                end(p,true);pairs.remove(p.generation);
            }
        }
        for(Map.Entry<String,String> e:desired.entrySet()){
            if(pairs.containsKey(e.getValue())||pairs.size()>=(multi?2:1))continue;
            int port=host?29841:29842;
            while(portUsed(port))port++;
            pairs.put(e.getValue(),new Pair(e.getKey(),e.getValue(),port));
        }
        if(changed)main.post(timer);
    }
    private boolean portUsed(int port){for(Pair p:pairs.values())if(p.port==port)return true;return false;}
    @Override public void reset(){
        main.removeCallbacks(timer);
        clearIdentity(true);
        pairs.clear();room=self=null;peers=null;identityRetry=0;
    }
    private void cancel(String generation){cancel(generation,null);}
    private void cancel(String generation,String id){
        try{
            JSONObject message=frame("nexus_pair_cancel");
            if(generation!=null)message.put("generation",generation);
            if(id!=null)message.put("id",id);
            sender.send(message);
        }catch(Exception ignored){}
    }
    private void dispose(Attempt a){
        if(a==null)return;
        a.allowed.set(false);
        if(a.lease!=null)a.lease.revoke();
        if(a.exchange!=null)a.exchange.close();
    }
    private void end(Pair p,boolean notify){
        Attempt a=p.attempt,b=p.candidate,c=p.retiring;
        p.attempt=p.candidate=p.retiring=null;
        if(a==null&&b==null&&c==null)return;
        dispose(a);dispose(b);dispose(c);
        if(peers!=null)peers.detachNexus(p.peer,p.generation);
        if(notify){if(multi)cancel(p.generation);else clearIdentity(true);}
    }
    private void clearIdentity(boolean notify){
        boolean had=identityPhase!=0;
        epoch++;
        identityPhase=proofRevision=0;identity=null;proofUntil=0;
        for(Pair p:pairs.values()){had|=p.attempt!=null||p.candidate!=null||p.retiring!=null;end(p,false);}
        if(notify&&had)cancel(null);
    }
    private void failAll(){
        clearIdentity(true);
        identityRetry=System.nanoTime()+3*SECOND;
    }
    private void fail(Pair p,Attempt a){
        if(a==null)return;
        if(!multi){if(p.attempt==a)failAll();return;}
        if(p.candidate==a){p.candidate=null;p.rotateRetry=System.nanoTime()+2*SECOND;}
        else if(p.retiring==a)p.retiring=null;
        else if(p.attempt==a){p.attempt=null;p.retryAt=System.nanoTime()+3*SECOND;}
        else return;
        dispose(a);
        if(a.pair!=null){
            if(peers!=null)peers.detachNexusEpoch(p.peer,p.generation,a.pair);
            cancel(p.generation,a.pair);
        }else if(p.attempt==null&&p.candidate==null&&p.retiring==null)cancel(p.generation);
    }
    private void activated(Pair p,Attempt a){
        if(p.candidate!=a)return;
        Attempt old=p.attempt;
        p.attempt=a;p.candidate=null;p.retiring=old;
        // Worker drains the old epoch and calls its individual close callback.
    }
    private static JSONObject frame(String type)throws Exception{return new JSONObject().put("type",type);}
    private void send(JSONObject value)throws Exception{
        if(!sender.send(value))throw new IllegalStateException("Nexus lobby unavailable");
    }
    private static boolean same(NexusRuntime.Identity a,NexusRuntime.Identity b){
        return a!=null&&b!=null&&a.node.equals(b.node)&&a.ipv4.equals(b.ipv4);
    }
    private NexusRuntime.Identity snapshot(){NexusRuntime node=runtime;return node==null?null:node.snapshot();}
    private void identityRequest(boolean refresh)throws Exception{
        identityStarted=System.nanoTime();identityPhase=1;
        send(frame(refresh?"nexus_identity_refresh":"nexus_identity_begin").put("nodeId",identity.node));
    }
    private void tick(){
        if(room==null)return;
        long now=System.nanoTime();
        try{
            NexusRuntime.Identity node=snapshot();
            if(identityPhase!=0&&!same(identity,node))failAll();
            if(identityPhase==0&&node!=null&&!pairs.isEmpty()&&now>=identityRetry){
                identity=node;identityRequest(false);
            }
            if(identityPhase!=0&&identityPhase!=4&&now-identityStarted>=12*SECOND)failAll();
            if(proofUntil!=0&&now>=proofUntil)failAll();
            boolean refresh=false;
            for(Pair p:new ArrayList<>(pairs.values())){
                if(p.attempt==null&&p.candidate==null&&p.retiring==null&&identityPhase==4&&now>=p.retryAt&&proofUntil-now>=2*SECOND){
                    try{offer(p,null);}catch(Exception|LinkageError error){fail(p,p.attempt);}
                }
                for(Attempt a:new Attempt[]{p.attempt,p.candidate}){
                    if(a==null)continue;
                    try{
                        if(a.lease==null){if(now-a.started>=10*SECOND)fail(p,a);}
                        else{
                            a.lease.check();
                            if(a.phase==4&&a.lease.beginRefresh())a.phase=5;
                            if(a.phase==5){
                                if(identityPhase==4&&proofRevision>a.approved)renew(p,a);
                                else if(identityPhase==4)refresh=true;
                            }
                        }
                    }catch(Exception|LinkageError error){fail(p,a);}
                }
                Attempt active=p.attempt;
                if(rotation&&active!=null&&active.lease!=null&&active.pair!=null&&
                   p.candidate==null&&p.retiring==null&&now>=p.rotateRetry&&identityPhase==4&&proofUntil-now>=5*SECOND&&
                   active.lease.hardDeadline()-now<=12*SECOND&&active.lease.deadline()-now>=1_500_000_000L){
                    try{offer(p,active);}catch(Exception|LinkageError error){fail(p,p.candidate);}
                }
            }
            if(refresh&&identityPhase==4)identityRequest(true);
        }catch(Exception|LinkageError error){failAll();}
        if(room!=null)main.postDelayed(timer,250);
    }
    private void sign(JSONObject challenge)throws Exception{
        NexusRuntime.Identity expected=identity;
        if(expected==null||!network.equals(challenge.getString("networkId"))||
                !expected.node.equals(challenge.getString("nodeId")))throw new IllegalStateException("identity binding");
        String id=challenge.getString("challengeId");
        byte[] bytes=NexusIdentityChallenge.transcript(network,expected.node,id,challenge.getString("nonce"));
        long token=epoch;identityPhase=2;
        if(!nodeWorker.post(()->{
            String proof=null;
            try{
                if(same(expected,snapshot())){
                    byte[] raw=NativeNode.signIdentityChallenge(bytes);
                    if(raw!=null)try{
                        if(raw.length==96)proof=Base64.getUrlEncoder().withoutPadding().encodeToString(raw);
                    }finally{Arrays.fill(raw,(byte)0);}
                }
            }catch(RuntimeException|LinkageError ignored){}
            final String signed=proof;
            main.post(()->{
                if(epoch!=token||identityPhase!=2)return;
                try{
                    if(signed==null||!same(expected,snapshot()))throw new IllegalStateException("signer unavailable");
                    identityPhase=3;proofSent=System.nanoTime();
                    send(frame("nexus_identity_proof").put("challengeId",id).put("signature",signed));
                }catch(Exception e){failAll();}
            });
        }))throw new IllegalStateException("node worker unavailable");
    }
    private void offer(Pair p,Attempt old)throws Exception{
        Attempt a=new Attempt(identity);
        if(old==null){p.attempt=a;a.port=p.port;}
        else {p.candidate=a;a.replaces=old.pair;a.port=old.port==p.port?p.port+10:p.port;}
        a.exchange=new NexusPeerExchange();a.nonce=NexusHandshake.newNonce();
        a.offered=System.nanoTime();a.approved=proofRevision;a.phase=3;
        JSONObject value=frame("nexus_pair_offer").put("room",room).put("link",p.generation).put("to",p.peer)
                .put("nonce",a.nonce).put("publicKey",a.exchange.publicKey()).put("port",a.port)
                .put("transport","tcp").put("tcpVersion",1).put("gameFrameVersion",1).put("leaseVersion",1);
        if(a.replaces!=null)value.put("replaces",a.replaces);
        send(value);
    }
    private void renew(Pair p,Attempt a)throws Exception{
        String nonce=NexusHandshake.newNonce();
        int seq=a.lease.request(nonce);a.requested=proofRevision;a.phase=8;
        send(frame("nexus_pair_renew").put("id",a.lease.id()).put("generation",p.generation)
                .put("leaseSeq",seq).put("nonce",nonce));
    }
    private static long integer(JSONObject o,String key,long min,long max)throws Exception{
        Object value=o.get(key);
        if(!(value instanceof Number))throw new IllegalStateException("invalid "+key);
        double n=((Number)value).doubleValue();
        if(!Double.isFinite(n)||n!=Math.rint(n)||n<min||n>max)throw new IllegalStateException("invalid "+key);
        return (long)n;
    }
    private static byte[] address(String value){
        String[] fields=value.split("\\.",-1);
        if(fields.length!=4)throw new IllegalArgumentException("endpoint");
        byte[] out=new byte[4];
        for(int i=0;i<4;i++){
            if(!fields[i].matches("0|[1-9][0-9]{0,2}"))throw new IllegalArgumentException("endpoint");
            int n=Integer.parseInt(fields[i]);if(n>255)throw new IllegalArgumentException("endpoint");
            out[i]=(byte)n;
        }
        int a=out[0]&255,b=out[1]&255;
        if(!(a==10||a==172&&b>=16&&b<=31||a==192&&b==168))throw new IllegalArgumentException("private endpoint required");
        return out;
    }
    private void ready(Pair p,Attempt a,JSONObject value)throws Exception{
        String role=host?"host":"guest",otherRole=host?"guest":"host";
        JSONObject ctx=value.getJSONObject("context"),own=value.getJSONObject(role),other=value.getJSONObject(otherRole);
        String pairId=ctx.getString("link");
        if(!java.util.Objects.equals(a.replaces,value.optString("replaces",null))||
                !same(a.identity,snapshot())||!role.equals(value.getString("role"))||
                !network.equals(value.getString("networkId"))||!p.generation.equals(value.getString("generation"))||
                !room.equals(ctx.getString("room"))||!self.equals(ctx.getString(role))||!p.peer.equals(ctx.getString(otherRole))||
                !a.nonce.equals(ctx.getString(role+"Nonce"))||!a.identity.node.equals(own.getString("nodeId"))||
                a.identity.node.equals(other.getString("nodeId"))||!a.identity.ipv4.equals(own.getString("ipv4"))||
                a.identity.ipv4.equals(other.getString("ipv4"))||!a.exchange.publicKey().equals(own.getString("publicKey"))||
                integer(own,"port",1024,65535)!=a.port||!pairId.matches("[A-Za-z0-9_-]{43}")||
                (a.pair!=null&&!a.pair.equals(pairId))||!"tcp".equals(value.getString("transport"))||value.has("udpVersion"))
            throw new IllegalStateException("stale or invalid Nexus grant");
        integer(value,"tcpVersion",1,1);integer(value,"gameFrameVersion",1,1);
        integer(value,"leaseVersion",1,1);integer(value,"leaseSeq",0,0);
        a.pair=pairId;
        a.lease=new NexusRenewableLease(pairId,p.generation,a.offered,integer(value,"ttlMs",1500,8000),
                integer(value,"hardTtlMs",60000,60000),System::nanoTime);
        String bound=NexusRenewableLease.boundLink(NexusGameBridge.boundLink(NexusTcpLink.boundLink(pairId)));
        NexusHandshake.Context context=new NexusHandshake.Context(room,bound,ctx.getString("host"),ctx.getString("guest"),
                ctx.getString("hostNonce"),ctx.getString("guestNonce"));
        byte[] endpoint=address(other.getString("ipv4"));
        int remotePort=(int)integer(other,"port",1024,65535);
        byte[] key=a.exchange.derive(other.getString("publicKey"));
        a.exchange=null;a.phase=4;
        if(!NexusGameLink.connectEpoch(peers,p.peer,p.generation,endpoint,a.port,remotePort,
                host?NexusHandshake.Role.HOST:NexusHandshake.Role.GUEST,context,a.lease,key,a.allowed::get,
                ()->main.post(()->fail(p,a)),a.pair,a.replaces,()->main.post(()->activated(p,a))))
            throw new IllegalStateException("connection already busy");
    }
    @Override public void receive(JSONObject value){
        String type=value.optString("type");
        if(type.startsWith("nexus_identity_")){
            if(identityPhase==0)return;
            try{
                if("nexus_identity_challenge".equals(type)&&identityPhase==1)sign(value);
                else if("nexus_identity_result".equals(type)){
                    if(!value.optBoolean("ok"))throw new IllegalStateException("identity rejected");
                    if(identityPhase==3){
                        proofUntil=proofSent+integer(value,"leaseMs",1,15000)*1_000_000L;
                        proofRevision++;identityPhase=4;
                    }
                }else if("nexus_identity_revoked".equals(type))failAll();
            }catch(Exception|LinkageError error){failAll();}
            return;
        }
        String generation=value.optString("generation");
        Pair p=pairs.get(generation);
        if(p==null&&generation.isEmpty()&&pairs.size()==1)p=pairs.values().iterator().next();
        if(p==null)return;
        String id=value.optString("id");
        if("nexus_pair_ready".equals(type))id=value.optJSONObject("context")==null?"":value.optJSONObject("context").optString("link");
        Attempt a=null;
        for(Attempt option:new Attempt[]{p.attempt,p.candidate,p.retiring})
            if(option!=null&&!id.isEmpty()&&id.equals(option.pair)){a=option;break;}
        if(a==null){
            String replaces=value.optString("replaces");
            if(!replaces.isEmpty()&&p.candidate!=null&&replaces.equals(p.candidate.replaces) )a=p.candidate;
            else if(replaces.isEmpty()&&p.attempt!=null&&p.attempt.pair==null&&p.attempt.replaces==null)a=p.attempt;
        }
        if(a==null&&"nexus_pair_rejected".equals(type)&&id.isEmpty()&&value.optString("replaces").isEmpty()&&p.candidate==null&&p.retiring==null)a=p.attempt;
        if(a==null)return;
        try{
            switch(type){
                case "nexus_pair_waiting":
                    if(a.phase==3)a.pair=value.getString("id");
                    break;
                case "nexus_pair_ready":
                    if(a.phase==3)ready(p,a,value);
                    break;
                case "nexus_pair_renewed":
                    if(a.phase==8){
                        a.lease.accept(value.getString("id"),value.getString("generation"),
                                (int)integer(value,"leaseSeq",1,32),value.getString("nonce"),integer(value,"ttlMs",1500,8000));
                        a.approved=a.requested;a.phase=4;
                    }
                    break;
                case "nexus_pair_revoked":
                    if(a.pair==null||a.pair.equals(value.optString("id")))fail(p,a);
                    break;
                case "nexus_pair_rejected": fail(p,a);break;
                default: break;
            }
        }catch(Exception|LinkageError error){fail(p,a);}
    }
}

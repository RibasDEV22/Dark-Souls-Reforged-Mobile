package com.dsrnative.app;

import android.content.Context;
import android.os.Handler;
import android.os.HandlerThread;
import com.dsrnative.nexus.NativeNode;
import org.json.JSONObject;
import java.util.Arrays;
import java.util.Base64;
import java.util.Locale;
import java.util.concurrent.atomic.AtomicBoolean;

/** Opt-in, two-member game trial on the existing authenticated lobby socket.
 * Control state belongs to the main handler; native identity signing is posted
 * to the process node worker. Link I/O belongs to the peer worker. */
final class PrivateNexusGameControl implements NexusGameControl {
    private static final long SECOND=1_000_000_000L;
    private static final String NETWORK=BuildConfig.NEXUS_NETWORK_ID.toLowerCase(Locale.ROOT);
    private static Handler nodeWorker;
    private static volatile NexusRuntime runtime;

    private static synchronized void startNode(Context context){
        if(nodeWorker!=null)return;
        HandlerThread thread=new HandlerThread("DSRM-Nexus-Node");
        thread.start();
        nodeWorker=new Handler(thread.getLooper());
        nodeWorker.post(()->{
            NexusRuntime node=new NexusRuntime(context.getApplicationContext(),nodeWorker,
                    state->android.util.Log.i("DSRNative","Nexus node: "+state));
            runtime=node;
            node.start(NETWORK);
        });
    }
    private final Handler main;
    private final Sender sender;
    private final Runnable timer=this::tick;
    private String room,self,peer,generation;
    private boolean host;
    private MultiplayerPeers peers;
    private Attempt attempt;
    private long retryAt;

    private static final class Attempt {
        final AtomicBoolean allowed=new AtomicBoolean(true);
        final NexusRuntime.Identity identity;
        final long started=System.nanoTime();
        int phase; // 0 challenge, 1 signing, 2 proof result, 3 ready, 4 active, 5 refresh challenge, 6 signing, 7 result, 8 renewal
        long offered;
        String nonce,pair;
        NexusPeerExchange exchange;
        NexusRenewableLease lease;
        Attempt(NexusRuntime.Identity identity){this.identity=identity;}
    }
    PrivateNexusGameControl(Context context,Handler main,Sender sender){
        this.main=main;this.sender=sender;startNode(context);
    }
    @Override public void update(String room,String self,String peer,String generation,boolean host,MultiplayerPeers peers){
        if(room.equals(this.room)&&self.equals(this.self)&&peer.equals(this.peer)&&
                generation.equals(this.generation)&&this.peers==peers&&this.host==host)return;
        reset();
        this.room=room;this.self=self;this.peer=peer;this.generation=generation;this.host=host;this.peers=peers;
        main.post(timer);
    }
    @Override public void reset(){
        main.removeCallbacks(timer);
        end(true);
        room=self=peer=generation=null;peers=null;retryAt=0;
    }
    private void end(boolean cancel){
        Attempt a=attempt;attempt=null;
        if(a==null)return;
        a.allowed.set(false);
        if(a.lease!=null)a.lease.revoke();
        if(a.exchange!=null)a.exchange.close();
        if(peers!=null&&peer!=null)peers.detachNexus(peer,generation);
        if(cancel)try{sender.send(frame("nexus_pair_cancel"));}catch(Exception ignored){}
    }
    private void fail(){
        end(true);
        retryAt=System.nanoTime()+3*SECOND;
    }
    private static JSONObject frame(String type)throws Exception{return new JSONObject().put("type",type);}
    private void send(JSONObject value)throws Exception{
        if(!sender.send(value))throw new IllegalStateException("Nexus lobby unavailable");
    }
    private static boolean same(NexusRuntime.Identity a,NexusRuntime.Identity b){
        return a!=null&&b!=null&&a.node.equals(b.node)&&a.ipv4.equals(b.ipv4);
    }
    private NexusRuntime.Identity snapshot(){NexusRuntime node=runtime;return node==null?null:node.snapshot();}
    private void tick(){
        if(room==null)return;
        try{
            NexusRuntime.Identity identity=snapshot();
            Attempt a=attempt;
            long now=System.nanoTime();
            if(a==null){
                if(identity!=null&&now>=retryAt){
                    attempt=new Attempt(identity);
                    send(frame("nexus_identity_begin").put("nodeId",identity.node));
                }
            }else{
                if(!same(a.identity,identity))throw new IllegalStateException("node changed");
                if(a.lease==null){
                    if(now-a.started>=20*SECOND)throw new IllegalStateException("pair timeout");
                }else{
                    a.lease.check();
                    if(a.phase==4&&a.lease.beginRefresh()){
                        a.phase=5;
                        send(frame("nexus_identity_refresh").put("nodeId",identity.node));
                    }
                }
            }
        }catch(Exception|LinkageError error){fail();}
        if(room!=null)main.postDelayed(timer,250);
    }
    private void sign(Attempt a,JSONObject challenge,boolean refresh)throws Exception{
        if(!NETWORK.equals(challenge.getString("networkId"))||
                !a.identity.node.equals(challenge.getString("nodeId")))throw new IllegalStateException("identity binding");
        String id=challenge.getString("challengeId");
        byte[] bytes=NexusIdentityChallenge.transcript(NETWORK,a.identity.node,id,challenge.getString("nonce"));
        a.phase=refresh?6:1;
        if(!nodeWorker.post(()->{
            String proof=null;
            try{
                if(a.allowed.get()&&same(a.identity,snapshot())){
                    byte[] raw=NativeNode.signIdentityChallenge(bytes);
                    if(raw!=null)try{
                        if(raw.length==96)proof=Base64.getUrlEncoder().withoutPadding().encodeToString(raw);
                    }finally{Arrays.fill(raw,(byte)0);}
                }
            }catch(RuntimeException|LinkageError ignored){}
            final String signed=proof;
            main.post(()->{
                if(attempt!=a)return;
                try{
                    if(signed==null||!same(a.identity,snapshot()))throw new IllegalStateException("signer unavailable");
                    a.phase=refresh?7:2;
                    send(frame("nexus_identity_proof").put("challengeId",id).put("signature",signed));
                }catch(Exception e){fail();}
            });
        }))throw new IllegalStateException("node worker unavailable");
    }
    private int port(){return host?29841:29842;}
    private void offer(Attempt a)throws Exception{
        a.exchange=new NexusPeerExchange();
        a.nonce=NexusHandshake.newNonce();
        a.offered=System.nanoTime();a.phase=3;
        send(frame("nexus_pair_offer").put("room",room).put("link",generation).put("to",peer)
                .put("nonce",a.nonce).put("publicKey",a.exchange.publicKey()).put("port",port())
                .put("transport","tcp").put("tcpVersion",1).put("gameFrameVersion",1).put("leaseVersion",1));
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
    private void ready(Attempt a,JSONObject value)throws Exception{
        String role=host?"host":"guest",otherRole=host?"guest":"host";
        JSONObject ctx=value.getJSONObject("context"),own=value.getJSONObject(role),other=value.getJSONObject(otherRole);
        String pairId=ctx.getString("link");
        if(!same(a.identity,snapshot())||!role.equals(value.getString("role"))||
                !NETWORK.equals(value.getString("networkId"))||!generation.equals(value.getString("generation"))||
                !room.equals(ctx.getString("room"))||!self.equals(ctx.getString(role))||!peer.equals(ctx.getString(otherRole))||
                !a.nonce.equals(ctx.getString(role+"Nonce"))||!a.identity.node.equals(own.getString("nodeId"))||
                a.identity.node.equals(other.getString("nodeId"))||!a.identity.ipv4.equals(own.getString("ipv4"))||
                a.identity.ipv4.equals(other.getString("ipv4"))||!a.exchange.publicKey().equals(own.getString("publicKey"))||
                integer(own,"port",1024,65535)!=port()||!pairId.matches("[A-Za-z0-9_-]{43}")||
                (a.pair!=null&&!a.pair.equals(pairId))||!"tcp".equals(value.getString("transport"))||value.has("udpVersion"))
            throw new IllegalStateException("stale or invalid Nexus grant");
        integer(value,"tcpVersion",1,1);integer(value,"gameFrameVersion",1,1);
        integer(value,"leaseVersion",1,1);integer(value,"leaseSeq",0,0);
        a.pair=pairId;
        a.lease=new NexusRenewableLease(pairId,generation,a.offered,integer(value,"ttlMs",1500,8000),
                integer(value,"hardTtlMs",60000,60000),System::nanoTime);
        String bound=NexusRenewableLease.boundLink(NexusGameBridge.boundLink(NexusTcpLink.boundLink(pairId)));
        NexusHandshake.Context context=new NexusHandshake.Context(room,bound,ctx.getString("host"),ctx.getString("guest"),
                ctx.getString("hostNonce"),ctx.getString("guestNonce"));
        byte[] endpoint=address(other.getString("ipv4"));
        int remotePort=(int)integer(other,"port",1024,65535);
        byte[] key=a.exchange.derive(other.getString("publicKey"));
        a.exchange=null;a.phase=4;
        if(!NexusGameLink.connect(peers,peer,generation,endpoint,port(),remotePort,
                host?NexusHandshake.Role.HOST:NexusHandshake.Role.GUEST,context,a.lease,key,a.allowed::get,
                ()->main.post(()->{if(attempt==a)fail();})))
            throw new IllegalStateException("connection already busy");
    }
    @Override public void receive(JSONObject value){
        Attempt a=attempt;
        if(a==null)return;
        String type=value.optString("type");
        try{
            switch(type){
                case "nexus_identity_challenge":
                    if(a.phase==0||a.phase==5)sign(a,value,a.phase==5);
                    break;
                case "nexus_identity_result":
                    if(!value.optBoolean("ok"))throw new IllegalStateException("identity rejected");
                    integer(value,"leaseMs",1,15000);
                    if(a.phase==2)offer(a);
                    else if(a.phase==7){
                        String nonce=NexusHandshake.newNonce();
                        int seq=a.lease.request(nonce);a.phase=8;
                        send(frame("nexus_pair_renew").put("id",a.lease.id()).put("generation",generation)
                                .put("leaseSeq",seq).put("nonce",nonce));
                    }
                    break;
                case "nexus_pair_waiting":
                    if(a.phase==3)a.pair=value.getString("id");
                    break;
                case "nexus_pair_ready":
                    if(a.phase==3)ready(a,value);
                    break;
                case "nexus_pair_renewed":
                    if(a.phase==8){
                        a.lease.accept(value.getString("id"),value.getString("generation"),
                                (int)integer(value,"leaseSeq",1,32),value.getString("nonce"),integer(value,"ttlMs",1500,8000));
                        a.phase=4;
                    }
                    break;
                case "nexus_pair_revoked":
                    if(a.pair==null||a.pair.equals(value.optString("id")))fail();
                    break;
                case "nexus_pair_rejected":
                case "nexus_identity_revoked": fail();break;
                default: break;
            }
        }catch(Exception|LinkageError e){fail();}
    }
}

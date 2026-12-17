package com.dsrnative.app;

import android.os.Handler;
import android.os.SystemClock;
import org.json.JSONObject;
import okhttp3.OkHttpClient;
import okhttp3.Request;
import okhttp3.Response;
import okhttp3.WebSocket;
import okhttp3.WebSocketListener;
import okio.ByteString;
import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.util.Arrays;
import java.util.LinkedHashMap;
import java.util.Map;
import java.util.TreeMap;
import java.util.zip.Deflater;
import java.util.zip.Inflater;

/** Pair-local, worker-confined transport. The relay forwards opaque frames.
 * Reliable messages are acknowledged and delivered in order across both paths;
 * pose snapshots are replaceable and never replayed. */
final class AdaptiveTransport {
    interface Events {
        boolean direct(byte[] frame);
        void state(MultiplayerPeers.State state);
        void message(String text);
        void route(int ping, String route);
        void request(String avoid, boolean renew);
        void startDirect();
    }
    private static final int MAX=AdaptiveFrameWire.MAX, HEADER=AdaptiveFrameWire.HEADER, MAGIC=AdaptiveFrameWire.MAGIC;
    private static final int DATA=AdaptiveFrameWire.DATA, ACK=AdaptiveFrameWire.ACK, PING=AdaptiveFrameWire.PING, PONG=AdaptiveFrameWire.PONG;
    private static final int MAX_PENDING=64, MAX_BYTES=256*1024;
    private final Handler worker;
    private final OkHttpClient http;
    private final Events events;
    private final boolean nexusExclusive;
    private final Deflater deflater=new Deflater(1,true);
    private final Inflater inflater=new Inflater(true);
    private final Map<Integer,byte[]> pending=new LinkedHashMap<>();
    private final TreeMap<Integer,String> incoming=new TreeMap<>();
    private int queuedBytes, sendSeq, recvSeq, poseSeq, lastPose;
    private boolean alternateRecovery;
    private final byte[] compressScratch=new byte[MAX], inflateScratch=new byte[MAX+1];
    private int directProofs, pingSeq;
    private long directPingAt, relayPingAt, directLastPong, nextRenew, lastRequest, born=SystemClock.elapsedRealtime();
    private int directPing=-1, relayPing=-1;
    private String node="", pair="";
    private boolean closed, directOpen, directStarted, directSelected, relayEverReady;
    private SocketPath active, candidate;
    private NexusPath nexusActive,nexusCandidate,nexusDraining;
    private boolean nexusReady;
    private long nexusFramesSent,nexusFramesReceived;

    private final class NexusPath {
        final String epoch;
        final NexusTransportAdapter adapter;
        final Runnable activated;
        boolean ready;
        long pingAt;
        NexusPath(String epoch,Runnable activated){
            this.epoch=epoch;this.activated=activated;
            adapter=new NexusTransportAdapter(worker,new NexusTransportAdapter.Events(){
                public void ready(boolean next){nexusPathReady(NexusPath.this,next);}
                public void frame(byte[] frame){
                    if(currentNexus(NexusPath.this)&&ready)receive(frame,true,null,NexusPath.this);
                }
                public void failed(Exception cause){removeNexus(NexusPath.this);}
            });
        }
    }
    private boolean currentNexus(NexusPath p){
        return !closed&&(p==nexusActive||p==nexusCandidate||p==nexusDraining);
    }
    private void refreshNexus(){
        nexusReady=(nexusActive!=null&&nexusActive.ready)||(nexusDraining!=null&&nexusDraining.ready);
        updateState();
    }
    void attachNexus(NexusTransportAdapter.Link link){
        attachNexusEpoch(link,"",null,null);
    }
    void attachNexusEpoch(NexusTransportAdapter.Link link,String epoch,String replaces,Runnable activated){
        if(closed||nexusCandidate!=null||nexusDraining!=null||
           (nexusActive!=null&&(replaces==null||!replaces.equals(nexusActive.epoch))))
            throw new IllegalStateException("Nexus epoch already attached or closed");
        NexusPath next=new NexusPath(epoch,activated);
        nexusCandidate=next;
        try{next.adapter.attach(link);}
        catch(RuntimeException ex){nexusCandidate=null;next.adapter.close();throw ex;}
    }
    private void nexusPathReady(NexusPath p,boolean ready){
        if(!currentNexus(p))return;
        p.ready=ready;
        if(ready&&p==nexusCandidate){
            NexusPath old=nexusActive;
            nexusActive=p;nexusCandidate=null;nexusDraining=old;
            if(old!=null)worker.postDelayed(()->{if(nexusDraining==old)removeNexus(old);},1500);
            if(p.activated!=null)p.activated.run();
        }
        refreshNexus();
        if(ready)flush();
    }
    private void removeNexus(NexusPath p){
        if(p==null)return;
        if(p==nexusActive)nexusActive=null;
        else if(p==nexusCandidate)nexusCandidate=null;
        else if(p==nexusDraining)nexusDraining=null;
        else return;
        p.ready=false;
        try{p.adapter.close();}finally{refreshNexus();}
    }
    void detachNexus(String epoch){
        for(NexusPath p:new NexusPath[]{nexusActive,nexusCandidate,nexusDraining})
            if(p!=null&&p.epoch.equals(epoch))removeNexus(p);
    }
    void detachNexus(){
        NexusPath[] paths={nexusActive,nexusCandidate,nexusDraining};
        nexusActive=nexusCandidate=nexusDraining=null;
        nexusReady=false;
        for(NexusPath p:paths)if(p!=null)try{p.adapter.close();}
        catch(RuntimeException e){android.util.Log.w("DSRNative","Nexus epoch close failed",e);}
        android.util.Log.i("DSRNative","Nexus D7 data frames queued="+nexusFramesSent+", received="+nexusFramesReceived);
        nexusFramesSent=nexusFramesReceived=0;
        updateState();
    }
    private MultiplayerPeers.State state=MultiplayerPeers.State.CONNECTING;
    private final Runnable timer=this::tick;
    AdaptiveTransport(Handler worker,OkHttpClient http,Events events){this(worker,http,events,false);}
    AdaptiveTransport(Handler worker,OkHttpClient http,Events events,boolean nexusExclusive){
        this.worker=worker;this.http=http;this.events=events;this.nexusExclusive=nexusExclusive;
        worker.postDelayed(timer,250);
    }
    private void state(MultiplayerPeers.State next){
        if(state!=next){state=next;events.state(next);}
    }
    private final class SocketPath {
        WebSocket ws;
        final String node;
        boolean ready;
        SocketPath(String node){this.node=node;}
        boolean send(byte[] data){return ready&&ws!=null&&ws.queueSize()<65536&&ws.send(ByteString.of(data));}
        void close(){ready=false;if(ws!=null)ws.cancel();}
    }
    void assign(JSONObject a){
        if(closed||nexusExclusive)return;
        String nextPair=a.optString("pair"), nextNode=a.optString("node"), url=a.optString("url"), ticket=a.optString("ticket");
        if(nextPair.isEmpty()||nextNode.isEmpty()||ticket.isEmpty()||!url.startsWith("wss://")||!url.endsWith("/v1/relay"))return;
        if(!pair.isEmpty()&&!pair.equals(nextPair))return;
        pair=nextPair;node=nextNode;
        nextRenew=SystemClock.elapsedRealtime()+Math.max(10000,Math.min(60000,a.optLong("renewAfterMs",60000)));
        String auth=MultiplayerClient.json("type","auth","ticket",ticket).toString();
        if(candidate!=null&&candidate.node.equals(node)){candidate.ws.send(auth);return;}
        if(active!=null&&active.node.equals(node)&&active.ready){active.ws.send(auth);return;}
        if(candidate!=null)candidate.close();
        SocketPath p=new SocketPath(node);candidate=p;
        try{
            p.ws=http.newWebSocket(new Request.Builder().url(url).build(),new WebSocketListener(){
                @Override public void onOpen(WebSocket ws,Response r){worker.post(()->{if(current(p))ws.send(auth);else ws.cancel();});}
                @Override public void onMessage(WebSocket ws,String text){worker.post(()->{
                    if(!current(p))return;
                    try{
                        String type=new JSONObject(text).optString("type");
                        if("peer_ready".equals(type)){
                            p.ready=true;relayEverReady=true;
                            if(candidate==p){SocketPath old=active;active=p;candidate=null;if(old!=null)old.close();}
                            startDirect();updateState();flush();
                        }else if("peer_offline".equals(type)){p.ready=false;updateState();}
                    }catch(Exception ignored){}
                });}
                @Override public void onMessage(WebSocket ws,ByteString data){if(data.size()<=MAX+HEADER)worker.post(()->{if(current(p)&&p.ready)receive(data.toByteArray(),false,p);});}
                @Override public void onClosing(WebSocket ws,int code,String reason){ws.close(1000,null);worker.post(()->lost(p));}
                @Override public void onFailure(WebSocket ws,Throwable error,Response r){worker.post(()->lost(p));}
                @Override public void onClosed(WebSocket ws,int code,String reason){worker.post(()->lost(p));}
            });
        }catch(RuntimeException ex){lost(p);}
    }
    private boolean current(SocketPath p){return !closed&&(p==active||p==candidate);}
    private void lost(SocketPath p){
        if(!current(p))return;
        p.close();if(p==active)active=null;if(p==candidate)candidate=null;
        updateState();
    }
    private boolean warmDirect;
    void keepDirectWarm(){warmDirect=true;startDirect();}
    private void startDirect(){if(!nexusExclusive&&!directStarted){directStarted=true;events.startDirect();}}
    void directState(MultiplayerPeers.State s){
        if(closed||nexusExclusive)return;
        directOpen=s==MultiplayerPeers.State.CONNECTED;
        if(!directOpen){directSelected=false;directProofs=0;directLastPong=0;directPing=-1;}
        updateState();
    }
    private boolean relayReady(){return active!=null&&active.ready;}
    private void updateState(){
        if(closed)return;
        if(nexusReady||(!nexusExclusive&&(relayReady()||(directOpen&&directSelected))))state(MultiplayerPeers.State.CONNECTED);
        else if(SystemClock.elapsedRealtime()-born>90000)state(MultiplayerPeers.State.FAILED);
        else if(state==MultiplayerPeers.State.CONNECTED)state(MultiplayerPeers.State.INTERRUPTED);
    }
    private static byte[] control(int kind,int seq){
        return AdaptiveFrameWire.control(kind,seq);
    }
    private byte[] encode(byte[] raw,boolean reliable,int seq,boolean packedPose){
        byte[] compressed=null;
        if(raw.length>=96){
            byte[] tmp=compressScratch;deflater.reset();deflater.setInput(raw);deflater.finish();
            int n=deflater.deflate(tmp,0,Math.min(tmp.length,raw.length));
            if(deflater.finished()&&n+12<raw.length)compressed=Arrays.copyOf(tmp,n);
        }
        byte[] data=compressed==null?raw:compressed;
        return AdaptiveFrameWire.data(data,reliable,(compressed==null?0:1)|(packedPose?2:0),seq);
    }
    boolean send(byte[] raw,boolean reliable){return send(raw,reliable,false);}
    boolean send(byte[] raw,boolean reliable,boolean packedPose){
        if(closed||raw.length==0||raw.length>MAX||state!=MultiplayerPeers.State.CONNECTED)return false;
        if(reliable&&(pending.size()>=MAX_PENDING||queuedBytes+raw.length+HEADER>MAX_BYTES))return false;
        int seq=reliable?++sendSeq:++poseSeq;
        byte[] frame=encode(raw,reliable,seq,packedPose);
        if(reliable){pending.put(seq,frame);queuedBytes+=frame.length;}
        boolean sent=sendBest(frame);
        return reliable||sent;
    }
    private boolean sendBest(byte[] frame){
        if(sendNexus(nexusActive,frame)||sendNexus(nexusDraining,frame)) {
            if((frame[2]&255)==DATA && ++nexusFramesSent==1)android.util.Log.i("DSRNative","Nexus first D7 data frame queued");
            return true;
        }
        if(nexusExclusive)return false;
        if(directSelected&&directOpen&&events.direct(frame))return true;
        if(relayReady()&&active.send(frame))return true;
        return directOpen&&directSelected&&events.direct(frame);
    }
    private boolean sendNexus(NexusPath p,byte[] frame){return p!=null&&p.ready&&p.adapter.send(frame);}
    private void reply(byte[] frame,boolean direct,SocketPath path,NexusPath viaNexus){
        if(viaNexus!=null){sendNexus(viaNexus,frame);return;}
        if(nexusExclusive)return;
        if(direct){if(directOpen)events.direct(frame);}
        else if(path!=null)path.send(frame);
    }
    void receiveDirect(byte[] frame){if(!nexusExclusive&&!closed&&directOpen)receive(frame,true,null);}
    private void receive(byte[] frame,boolean direct,SocketPath path){receive(frame,direct,path,null);}
    private void receive(byte[] frame,boolean direct,SocketPath path,NexusPath viaNexus){
        if(nexusExclusive&&viaNexus==null)return;
        if(frame.length<HEADER||frame.length>MAX+HEADER||frame[1]!=(byte)MAGIC||frame[0]<0||frame[0]>1)return;
        ByteBuffer b=ByteBuffer.wrap(frame);boolean reliable=b.get()==0;b.get();int kind=b.get()&255,flags=b.get()&255,seq=b.getInt();
        if(kind!=DATA){
            if(frame.length!=HEADER||flags!=0||!reliable)return;
            if(kind==ACK){byte[] old=pending.remove(seq);if(old!=null)queuedBytes-=old.length;}
            else if(kind==PING)reply(control(PONG,seq),direct,path,viaNexus);
            else if(kind==PONG&&seq==pingSeq){
                long now=SystemClock.elapsedRealtime(),elapsed=now-(viaNexus!=null?viaNexus.pingAt:direct?directPingAt:relayPingAt);
                if(elapsed<0||elapsed>10000)return;
                if(viaNexus!=null){events.route((int)elapsed,"nexus");return;}
                if(direct){directPing=(int)elapsed;directLastPong=now;directProofs++;
                    if(directProofs>=2){directSelected=true;updateState();flush();}
                }else relayPing=(int)elapsed;
                if(nexusReady)return;
                if(directSelected&&directPing>=0)events.route(directPing,"direct");
                else if(relayPing>=0)events.route(relayPing,"relay");
            }
            return;
        }
        if(seq<=0||flags>3||(reliable&&(flags&2)!=0))return;
        if(reliable&&seq<=recvSeq){reply(control(ACK,seq),direct,path,viaNexus);return;}
        if(reliable&&seq>recvSeq+MAX_PENDING)return;
        if(!reliable&&seq<=lastPose)return;
        byte[] raw=new byte[b.remaining()];b.get(raw);
        if((flags&1)!=0){
            try{
                inflater.reset();inflater.setInput(raw);byte[] out=inflateScratch;
                int n=inflater.inflate(out);
                if(!inflater.finished()||inflater.getRemaining()!=0||n>MAX)return;
                raw=Arrays.copyOf(out,n);
            }catch(Exception ex){return;}
        }
        String text=(flags&2)!=0?PosePacketCodec.unpack(raw):new String(raw,StandardCharsets.UTF_8);
        if(text==null||!text.startsWith("{")||text.length()>MAX)return;
        if(viaNexus!=null && ++nexusFramesReceived==1)android.util.Log.i("DSRNative","Nexus first valid D7 data frame received");
        if(!reliable){lastPose=seq;events.message(text);return;}
        incoming.putIfAbsent(seq,text);
        reply(control(ACK,seq),direct,path,viaNexus);
        while(incoming.containsKey(recvSeq+1))events.message(incoming.remove(++recvSeq));
    }
    private void flush(){
        int n=0;for(byte[] frame:pending.values()){if(n++>=8||!sendBest(frame))break;}
    }
    private long lastFlush,lastPing;
    private void tick(){
        if(closed)return;
        long now=SystemClock.elapsedRealtime();
        if(!nexusReady&&!directStarted&&now-born>=5000)startDirect();
        if(directSelected&&now-directLastPong>5000){directSelected=false;directProofs=0;updateState();}
        if(now-lastPing>=1500){
            lastPing=now;pingSeq++;
            byte[] p=control(PING,pingSeq);
            for(NexusPath route:new NexusPath[]{nexusActive,nexusDraining})if(route!=null&&route.ready){route.pingAt=now;sendNexus(route,p);}
            if(directOpen && (!nexusReady || warmDirect)){directPingAt=now;events.direct(p);}
            if(relayReady()){relayPingAt=now;active.send(p);}
        }
        if(now-lastFlush>=1000){lastFlush=now;flush();}
        if(!nexusExclusive&&now>=nextRenew&&nextRenew!=0&&now-lastRequest>=3000){
            lastRequest=now;nextRenew=now+10000;events.request(null,true);
        }else if(!nexusExclusive&&!nexusReady&&!relayReady()&&now-lastRequest>=12000&&now-born>=5000){
            lastRequest=now;alternateRecovery=!alternateRecovery;events.request(node.isEmpty()||!alternateRecovery?null:node,false);
        }
        updateState();worker.postDelayed(timer,250);
    }
    void close(){
        if(closed)return;closed=true;worker.removeCallbacks(timer);
        detachNexus();
        if(active!=null)active.close();if(candidate!=null)candidate.close();
        pending.clear();incoming.clear();deflater.end();inflater.end();
    }
}

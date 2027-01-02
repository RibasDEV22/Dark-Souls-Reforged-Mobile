package com.dsrnative.app;

import com.dsrnative.nexus.NativeNode;
import java.net.URI;
import java.util.Base64;
import java.util.concurrent.ArrayBlockingQueue;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.atomic.AtomicBoolean;
import java.util.concurrent.atomic.AtomicReference;
import okhttp3.*;
import org.json.JSONObject;

/** Private WSS control session. No credentials are logged or persisted. Worker owns lifecycle. */
final class NexusIdentityDiagnostic implements AutoCloseable {
    private final ArrayBlockingQueue<JSONObject> inbound=new ArrayBlockingQueue<>(8);
    private final AtomicBoolean failed=new AtomicBoolean();
    private final AtomicReference<JSONObject> session=new AtomicReference<>();
    private OkHttpClient client;
    private WebSocket socket;
    static String validateUrl(String value) {
        URI uri=URI.create(value);
        if(!"wss".equals(uri.getScheme()) || uri.getHost()==null || uri.getUserInfo()!=null ||
           uri.getRawQuery()!=null || uri.getRawFragment()!=null || !"/v1/lobby".equals(uri.getRawPath()))
            throw new IllegalArgumentException("expected trusted diagnostic WSS lobby URL");
        return uri.toASCIIString();
    }
    boolean alive(AtomicBoolean stop) {
        return !stop.get()&&!failed.get()&&NativeNode.poll()==NativeNode.READY;
    }
    JSONObject session(){return session.get();}
    JSONObject await(String type, AtomicBoolean stop) throws Exception {
        long start=System.nanoTime();
        while(alive(stop)&&System.nanoTime()-start<10_000_000_000L) {
            JSONObject frame=inbound.poll(100,TimeUnit.MILLISECONDS);
            if(frame==null)continue;
            if(failed.get())break;
            String actual=frame.optString("type");
            if(type.equals(actual))return frame;
            if("nexus_identity_result".equals(actual)&&!frame.optBoolean("ok"))
                throw new IllegalStateException("identity diagnostic rejected");
        }
        throw new IllegalStateException("diagnostic timed out or stopped");
    }
    JSONObject pollControl(){return inbound.poll();}
    void send(JSONObject frame) {
        WebSocket current=socket;
        if(failed.get()||current==null||!current.send(frame.toString()))
            throw new IllegalStateException("diagnostic socket unavailable");
    }
    JSONObject open(String url,AtomicBoolean stop) throws Exception {
        if(client!=null)throw new IllegalStateException("already opened");
        client=new OkHttpClient.Builder().connectTimeout(5,TimeUnit.SECONDS)
                .readTimeout(0,TimeUnit.SECONDS).pingInterval(10,TimeUnit.SECONDS).build();
        socket=client.newWebSocket(new Request.Builder().url(validateUrl(url)).build(),new WebSocketListener(){
            @Override public void onOpen(WebSocket ws,Response response) {
                try {
                    if(!ws.send(new JSONObject().put("type","hello").put("v",1).put("build","nexus-diagnostic").toString()))
                        failed.set(true);
                }catch(Exception e){failed.set(true);}
            }
            @Override public void onMessage(WebSocket ws,String text) {
                if(text.length()>8192)return; // ignore unrelated large directory snapshots
                try {
                    JSONObject frame=new JSONObject(text);
                    String type=frame.optString("type");
                    if("session".equals(type)){session.set(frame);return;}
                    if("nexus_identity_revoked".equals(type)||"nexus_pair_revoked".equals(type)||
                        "nexus_pair_rejected".equals(type)||"error".equals(type)){
                        failed.set(true);return;
                    }
                    if("welcome".equals(type)||"nexus_identity_challenge".equals(type)||
                            "nexus_identity_result".equals(type)||"nexus_pair_ready".equals(type)||"nexus_pair_renewed".equals(type)){
                        if(!inbound.offer(frame)){failed.set(true);ws.cancel();}
                    }
                }catch(Exception e){failed.set(true);}
            }
            @Override public void onFailure(WebSocket ws,Throwable error,Response response){failed.set(true);}
            @Override public void onClosing(WebSocket ws,int code,String reason){failed.set(true);}
            @Override public void onClosed(WebSocket ws,int code,String reason){failed.set(true);}
        });
        return await("welcome",stop);
    }
    long prove(String network,String nodeId,AtomicBoolean stop) throws Exception {
        send(new JSONObject().put("type","nexus_identity_begin").put("nodeId",nodeId));
        JSONObject challenge=await("nexus_identity_challenge",stop);
        submitProof(network,nodeId,challenge);
        return lease(await("nexus_identity_result",stop));
    }
    void submitProof(String network,String nodeId,JSONObject challenge)throws Exception{
        if(!network.equals(challenge.getString("networkId"))||!nodeId.equals(challenge.getString("nodeId")))
            throw new IllegalStateException("controller identity mismatch");
        String id=challenge.getString("challengeId");
        byte[] transcript=NexusIdentityChallenge.transcript(network,nodeId,id,challenge.getString("nonce"));
        byte[] proof=NativeNode.signIdentityChallenge(transcript);
        if(proof==null||proof.length!=96)throw new IllegalStateException("native identity signer unavailable");
        try{
            send(new JSONObject().put("type","nexus_identity_proof").put("challengeId",id)
                    .put("signature",Base64.getUrlEncoder().withoutPadding().encodeToString(proof)));
        }finally{java.util.Arrays.fill(proof,(byte)0);}
    }
    static long lease(JSONObject verified) throws Exception {
        long remaining=verified.optLong("leaseMs");
        if(!verified.optBoolean("ok")||remaining<=0||remaining>15000)
            throw new IllegalStateException("identity proof rejected");
        return remaining;
    }
    long run(String url,String network,String nodeId,AtomicBoolean stop) throws Exception {
        try {
            open(url,stop);prove(network,nodeId,stop);
            send(new JSONObject().put("type","nexus_identity_check"));
            return lease(await("nexus_identity_result",stop));
        }finally{close();}
    }
    @Override public void close(){
        failed.set(true);
        if(socket!=null){socket.close(1000,null);socket.cancel();socket=null;}
        if(client!=null){
            client.connectionPool().evictAll();
            client.dispatcher().executorService().shutdown();client=null;
        }
    }
}

package com.dsrnative.app;

import com.dsrnative.nexus.NativeNode;
import java.net.URI;
import java.util.Base64;
import java.util.concurrent.ArrayBlockingQueue;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.atomic.AtomicBoolean;
import okhttp3.*;
import org.json.JSONObject;

/** WSS diagnostic control path; no grants/gameplay, no key material outside native signer. */
final class NexusIdentityDiagnostic {
    private final ArrayBlockingQueue<JSONObject> inbound=new ArrayBlockingQueue<>(8);
    private final AtomicBoolean failed=new AtomicBoolean();
    static String validateUrl(String value) {
        URI uri=URI.create(value);
        if(!"wss".equals(uri.getScheme()) || uri.getHost()==null || uri.getUserInfo()!=null ||
           uri.getRawQuery()!=null || uri.getRawFragment()!=null || !"/v1/lobby".equals(uri.getRawPath()))
            throw new IllegalArgumentException("expected trusted diagnostic WSS lobby URL");
        return uri.toASCIIString();
    }
    private JSONObject await(String type, AtomicBoolean stop) throws Exception {
        long start=System.nanoTime();
        while(!stop.get() && !failed.get() && System.nanoTime()-start<10_000_000_000L) {
            if(NativeNode.poll()!=NativeNode.READY) throw new IllegalStateException("network changed");
            JSONObject frame=inbound.poll(100,TimeUnit.MILLISECONDS);
            if(frame==null) continue;
            String actual=frame.optString("type");
            if(type.equals(actual)) return frame;
            if("nexus_identity_revoked".equals(actual) ||
                    ("nexus_identity_result".equals(actual) && !frame.optBoolean("ok")))
                throw new IllegalStateException("identity diagnostic rejected");
        }
        throw new IllegalStateException("identity diagnostic timed out or stopped");
    }
    private static void send(WebSocket socket, JSONObject frame) {
        if(!socket.send(frame.toString())) throw new IllegalStateException("diagnostic socket unavailable");
    }
    long run(String url,String network,String nodeId,AtomicBoolean stop) throws Exception {
        OkHttpClient client=new OkHttpClient.Builder().connectTimeout(5,TimeUnit.SECONDS)
                .readTimeout(0,TimeUnit.SECONDS).pingInterval(10,TimeUnit.SECONDS).build();
        WebSocket socket=null;
        try {
            socket=client.newWebSocket(new Request.Builder().url(validateUrl(url)).build(),new WebSocketListener(){
                @Override public void onOpen(WebSocket ws,Response response) {
                    try {send(ws,new JSONObject().put("type","hello").put("v",1).put("build","nexus-diagnostic"));}
                    catch(Exception e){failed.set(true);}
                }
                @Override public void onMessage(WebSocket ws,String text) {
                    if(text.length()>8192) return; // ignore unrelated large lobby directory snapshots
                    try {
                        JSONObject frame=new JSONObject(text);
                        String type=frame.optString("type");
                        if("welcome".equals(type)||"nexus_identity_challenge".equals(type)||
                                "nexus_identity_result".equals(type)||"nexus_identity_revoked".equals(type)) {
                            if(!inbound.offer(frame)) {failed.set(true);ws.cancel();}
                        }
                    } catch(Exception e){failed.set(true);}
                }
                @Override public void onFailure(WebSocket ws,Throwable error,Response response){failed.set(true);}
                @Override public void onClosed(WebSocket ws,int code,String reason){failed.set(true);}
            });
            await("welcome",stop);
            send(socket,new JSONObject().put("type","nexus_identity_begin").put("nodeId",nodeId));
            JSONObject challenge=await("nexus_identity_challenge",stop);
            if(!network.equals(challenge.getString("networkId")) || !nodeId.equals(challenge.getString("nodeId")))
                throw new IllegalStateException("controller identity mismatch");
            String id=challenge.getString("challengeId");
            byte[] transcript=NexusIdentityChallenge.transcript(network,nodeId,id,challenge.getString("nonce"));
            byte[] proof=NativeNode.signIdentityChallenge(transcript);
            if(proof==null || proof.length!=96) throw new IllegalStateException("native identity signer unavailable");
            try {
                send(socket,new JSONObject().put("type","nexus_identity_proof").put("challengeId",id)
                        .put("signature",Base64.getUrlEncoder().withoutPadding().encodeToString(proof)));
            } finally { java.util.Arrays.fill(proof,(byte)0); }
            JSONObject verified=await("nexus_identity_result",stop);
            if(!verified.optBoolean("ok") || verified.optLong("leaseMs")<=0 || verified.optLong("leaseMs")>15000)
                throw new IllegalStateException("identity proof rejected");
            send(socket,new JSONObject().put("type","nexus_identity_check"));
            JSONObject rechecked=await("nexus_identity_result",stop);
            long remaining=rechecked.optLong("leaseMs");
            if(!rechecked.optBoolean("ok") || remaining<=0 || remaining>15000)
                throw new IllegalStateException("controller recheck rejected");
            // Diagnostic closes deliberately: the lease is revoked on socket close.
            return remaining;
        } finally {
            if(socket!=null){socket.close(1000,null);socket.cancel();}
            client.connectionPool().evictAll();
            client.dispatcher().executorService().shutdown();
        }
    }
}

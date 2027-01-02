package com.dsrnative.app;

import java.io.IOException;
import org.json.JSONObject;

/** Nonblocking worker state machine; never pauses TCP polling while waiting
 * for controller responses. Only the certified WSS channel can renew. */
final class NexusRoomLeaseControl {
    private final NexusIdentityDiagnostic ctl;
    private final NexusRenewableLease lease;
    private final String network,node;
    private int state; // 0 idle, 1 challenge, 2 proof result, 3 pair response
    NexusRoomLeaseControl(NexusIdentityDiagnostic ctl,NexusRenewableLease lease,String network,String node){
        this.ctl=ctl;this.lease=lease;this.network=network;this.node=node;
    }
    static long integral(JSONObject obj,String name,long min,long max)throws Exception{
        Object v=obj.get(name);
        if(!(v instanceof Number))throw new IOException("invalid numeric lease field");
        double n=((Number)v).doubleValue();
        if(!Double.isFinite(n)||n!=Math.rint(n)||n<min||n>max)throw new IOException("invalid numeric lease field");
        return (long)n;
    }
    void tick()throws Exception{
        try{
            lease.check();
            JSONObject frame=ctl.pollControl();
            if(frame!=null){
                String type=frame.getString("type");
                if(state==1&&"nexus_identity_challenge".equals(type)){
                    ctl.submitProof(network,node,frame);state=2;
                }else if(state==2&&"nexus_identity_result".equals(type)){
                    if(!Boolean.TRUE.equals(frame.opt("ok")))throw new IOException("identity refresh rejected");
                    integral(frame,"leaseMs",1,15000);
                    String nonce=NexusHandshake.newNonce();
                    int seq=lease.request(nonce);
                    ctl.send(new JSONObject().put("type","nexus_pair_renew").put("id",lease.id())
                            .put("generation",lease.generation()).put("leaseSeq",seq).put("nonce",nonce));
                    state=3;
                }else if(state==3&&"nexus_pair_renewed".equals(type)){
                    lease.accept(frame.getString("id"),frame.getString("generation"),
                            (int)integral(frame,"leaseSeq",1,32),frame.getString("nonce"),integral(frame,"ttlMs",1500,8000));
                    state=0;
                }else throw new IOException("unexpected renewal control");
            }
            if(state==0&&lease.beginRefresh()){
                ctl.send(new JSONObject().put("type","nexus_identity_refresh").put("nodeId",node));state=1;
            }
        }catch(Exception e){lease.revoke();throw e;}
    }
}

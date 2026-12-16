package com.dsrnative.app;

import com.dsrnative.nexus.NativeNode;
import java.util.Arrays;
import java.security.GeneralSecurityException;
import java.util.concurrent.atomic.AtomicBoolean;
import java.util.function.Consumer;
import org.json.JSONArray;
import org.json.JSONObject;

/** Isolated two-device diagnostic, never switches the game's transport. */
final class NexusRoomDiagnostic {
    private static final byte[] PAYLOAD={'N','X',2};
    private static final long WAIT_NS=90_000_000_000L;
    private static final class Roster {
        final String room,peer,link;
        Roster(String room,String peer,String link){this.room=room;this.peer=peer;this.link=link;}
        boolean same(Roster o){return o!=null&&room.equals(o.room)&&peer.equals(o.peer)&&link.equals(o.link);}
    }
    private static String uuid(String value){
        if(value==null||!value.matches("[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}"))
            throw new IllegalArgumentException("invalid room identity");
        return value;
    }
    private static Roster roster(JSONObject state,String room,String self,boolean host) throws Exception {
        if(state==null||state.isNull("room")||!room.equals(state.getJSONObject("room").getString("id")))return null;
        JSONArray members=state.getJSONArray("members");
        if(members.length()!=2||!self.equals(state.getString("self")))return null;
        JSONObject me=null,peer=null;
        for(int i=0;i<members.length();i++){
            JSONObject m=members.getJSONObject(i);
            if(!m.optBoolean("online"))return null;
            if(self.equals(m.getString("id")))me=m;else peer=m;
        }
        if(me==null||peer==null||!(host?"host":"ally").equals(me.getString("role"))||
                !(host?"ally":"host").equals(peer.getString("role")))return null;
        return new Roster(room,uuid(peer.getString("id")),uuid(peer.getString("link")));
    }
    private static byte[] ipv4(String address) {
        String[] fields=address.split("\\.",-1);
        if(fields.length!=4)throw new IllegalArgumentException("invalid address");
        byte[] result=new byte[4];
        for(int i=0;i<4;i++){
            if(!fields[i].matches("0|[1-9][0-9]{0,2}"))throw new IllegalArgumentException("invalid address");
            int n=Integer.parseInt(fields[i]);if(n>255)throw new IllegalArgumentException("invalid address");
            result[i]=(byte)n;
        }
        int a=result[0]&255,b=result[1]&255;
        if(!(a==10||a==172&&b>=16&&b<=31||a==192&&b==168))throw new IllegalArgumentException("private address required");
        return result;
    }
    private static int port(JSONObject endpoint) throws Exception {
        int p=endpoint.getInt("port");if(p<1024||p>65535)throw new IllegalArgumentException("invalid transport port");return p;
    }
    static void run(String url,String network,String nodeId,boolean host,String roomId,String password,int localPort,
                    boolean tcp,boolean gameFrames,boolean renewable,AtomicBoolean stop,Consumer<String> status) throws Exception {
        if(renewable&&!gameFrames)throw new IllegalArgumentException("renewal requires game-frame bridge");
        if(gameFrames&&!tcp)throw new IllegalArgumentException("game frame bridge requires TCP");
        if(android.os.Build.VERSION.SDK_INT<33)throw new GeneralSecurityException("XDH requires API 33");
        try(var ctl=new NexusIdentityDiagnostic();var exchange=new NexusPeerExchange()){
            String self=uuid(ctl.open(url,stop).getString("id"));
            JSONObject character=new JSONObject().put("name","Nexus Diagnostic").put("level",1);
            JSONObject command=new JSONObject().put("req",1).put("password",password).put("character",character);
            if(host)command.put("type","create").put("name","Nexus diagnostic").put("limit",2)
                    .put("difficulty","normal").put("allowInvasion",false).put("transport","p2p");
            else command.put("type","join").put("room",uuid(roomId)).put("role","ally");
            ctl.send(command);command.remove("password");password=null;
            long waitUntil=System.nanoTime()+WAIT_NS;
            String room=host?null:uuid(roomId);
            Roster pair=null;
            while(ctl.alive(stop)&&System.nanoTime()-waitUntil<0){
                JSONObject current=ctl.session();
                if(current!=null&&!current.isNull("room")){
                    String actual=uuid(current.getJSONObject("room").getString("id"));
                    if(room==null){room=actual;status.accept("Private diagnostic room ID: "+room+" — waiting for the second test device.");}
                    if(!room.equals(actual))throw new IllegalStateException("room changed");
                    pair=roster(current,room,self,host);
                    if(pair!=null)break;
                }
                Thread.sleep(50);
            }
            if(pair==null)throw new IllegalStateException("room not ready");
            status.accept("Two diagnostic devices in room. Proving controller identity…");
            ctl.prove(network,nodeId,stop);
            if(!pair.same(roster(ctl.session(),room,self,host)))throw new IllegalStateException("stale room");
            String nonce=NexusHandshake.newNonce(),role=host?"host":"guest";
            long offered=System.nanoTime();
            JSONObject offer=new JSONObject().put("type","nexus_pair_offer").put("room",room).put("link",pair.link)
                    .put("to",pair.peer).put("nonce",nonce).put("publicKey",exchange.publicKey()).put("port",localPort)
                    .put("transport",tcp?"tcp":"udp");
            offer.put(tcp?"tcpVersion":"udpVersion",tcp?1:2);
            if(gameFrames)offer.put("gameFrameVersion",1);if(renewable)offer.put("leaseVersion",1);ctl.send(offer);
            JSONObject ready=ctl.await("nexus_pair_ready",stop),ctx=ready.getJSONObject("context");
            JSONObject own=ready.getJSONObject(role),other=ready.getJSONObject(host?"guest":"host");
            Object transport=ready.opt("transport"),tcpVersion=ready.opt("tcpVersion");
            if(tcp?(!"tcp".equals(transport)||!(tcpVersion instanceof Number)||((Number)tcpVersion).doubleValue()!=1||ready.has("udpVersion")):
                    (transport!=null&&!"udp".equals(transport)||tcpVersion!=null))
                throw new IllegalStateException("transport negotiation mismatch");
            Object bridgeVersion=ready.opt("gameFrameVersion");
            if(gameFrames?(!(bridgeVersion instanceof Number)||((Number)bridgeVersion).doubleValue()!=1):ready.has("gameFrameVersion"))
                throw new IllegalStateException("game frame negotiation mismatch");
            Object version=ready.opt("udpVersion");
            if(version!=null&&(!(version instanceof Number)||(((Number)version).doubleValue()!=1&&((Number)version).doubleValue()!=2)))
                throw new IllegalStateException("invalid UDP version");
            boolean adaptive=version!=null&&((Number)version).doubleValue()==2;
            if(!role.equals(ready.getString("role"))||!network.equals(ready.getString("networkId"))||
                    !pair.link.equals(ready.getString("generation"))||!room.equals(ctx.getString("room"))||
                    !self.equals(ctx.getString(role))||!pair.peer.equals(ctx.getString(host?"guest":"host"))||
                    !nonce.equals(ctx.getString(host?"hostNonce":"guestNonce"))||
                    !nodeId.equals(own.getString("nodeId"))||nodeId.equals(other.getString("nodeId"))||
                    !exchange.publicKey().equals(own.getString("publicKey"))||localPort!=port(own)||
                    !NativeNode.virtualIpv4().equals(own.getString("ipv4"))||
                    own.getString("ipv4").equals(other.getString("ipv4"))||
                    !pair.same(roster(ctl.session(),room,self,host)))
                throw new IllegalStateException("pair binding changed");
            if(renewable){
                NexusRoomLeaseControl.integral(ready,"leaseVersion",1,1);
                NexusRoomLeaseControl.integral(ready,"leaseSeq",0,0);
            }else if(ready.has("leaseVersion")||ready.has("leaseSeq")||ready.has("hardTtlMs"))
                throw new IllegalStateException("unexpected lease upgrade");
            long ttl=NexusRoomLeaseControl.integral(ready,"ttlMs",1500,8000);
            if(ttl<1500||ttl>8000||!ctx.getString("link").matches("[A-Za-z0-9_-]{43}"))
                throw new IllegalStateException("invalid lease");
            // Conservative deadline anchored to the OFFER send, not the time we
            // received READY; transport never outlives the declared server lease.
            long deadline=offered+ttl*1_000_000L;
            if(deadline-System.nanoTime()<500_000_000L)throw new IllegalStateException("lease too short");
            String bound=tcp?NexusTcpLink.boundLink(ctx.getString("link")):NexusUdpCongestion.boundLink(ctx.getString("link"),adaptive);
            if(gameFrames)bound=NexusGameBridge.boundLink(bound);
            if(renewable)bound=NexusRenewableLease.boundLink(bound);
            final NexusRenewableLease lease=renewable?new NexusRenewableLease(ctx.getString("link"),pair.link,offered,ttl,
                    NexusRoomLeaseControl.integral(ready,"hardTtlMs",60000,60000),System::nanoTime):null;
            var context=new NexusHandshake.Context(room,bound,ctx.getString("host"),ctx.getString("guest"),
                    ctx.getString("hostNonce"),ctx.getString("guestNonce"));
            byte[] address=ipv4(other.getString("ipv4"));
            int remote=port(other);
            byte[] shared=exchange.derive(other.getString("publicKey"));
            int[] counts=new int[4],sent=new int[4];
            long completedAt=0;
            try{
                if(!ctl.alive(stop))throw new IllegalStateException("control lost");
                NexusHandshake.Role peerRole=host?NexusHandshake.Role.HOST:NexusHandshake.Role.GUEST;
                if(tcp){
                    try(var stream=NexusTcpLink.openNative(address,localPort,remote,host,deadline,()->ctl.alive(stop))){
                        if(!ctl.alive(stop)||!pair.same(roster(ctl.session(),room,self,host)))
                            throw new IllegalStateException("control or roster lost");
                        try(var link=renewable?NexusTcpLink.openRenewable(stream,shared,context,peerRole,lease):
                                NexusTcpLink.open(stream,shared,context,peerRole,deadline)){
                            if(gameFrames){
                                final Roster expected=pair;final String activeRoom=room;
                                try(var bridge=NexusGameBridge.open(link)){
                                    if(renewable){
                                        var renewal=new NexusRoomLeaseControl(ctl,lease,network,nodeId);
                                        NexusGameDiagnostic.runRenewable(bridge,host,lease,()->{
                                            if(!ctl.alive(stop)||!expected.same(roster(ctl.session(),activeRoom,self,host))){
                                                lease.revoke();return false;
                                            }
                                            renewal.tick();return true;
                                        });
                                    }else NexusGameDiagnostic.run(bridge,host,deadline,
                                            ()->ctl.alive(stop)&&expected.same(roster(ctl.session(),activeRoom,self,host)));
                                }
                                status.accept(renewable?"Renewable TCP: three fresh bilateral renewals, twenty exact D7 frames exchanged. Test closed.":
                                        "Authenticated TCP game-frame bridge: five exact D7 frames exchanged, including 8200-byte record. Test closed.");
                                return;
                            }
                            int kind=1;long next=0;
                            while(ctl.alive(stop)&&pair.same(roster(ctl.session(),room,self,host))&&System.nanoTime()-deadline<0){
                                var packet=link.poll();
                                if(packet!=null&&packet.kind>=1&&packet.kind<=3&&Arrays.equals(packet.payload,PAYLOAD))counts[packet.kind]++;
                                long now=System.nanoTime();
                                if(link.isReady()&&sent[kind]<2&&now-next>=0){
                                    if(link.send(kind,PAYLOAD)){sent[kind]++;kind=kind%3+1;}
                                    next=now+100_000_000L;
                                }
                                if(counts[1]>=2&&counts[2]>=2&&counts[3]>=2&&sent[1]==2&&sent[2]==2&&sent[3]==2&&link.idle()){
                                    if(!ctl.alive(stop)||!pair.same(roster(ctl.session(),room,self,host))||System.nanoTime()-deadline>=0)
                                        throw new IllegalStateException("control or lease lost");
                                    status.accept("Authenticated private TCP v1: six test records received and six flushed to TCP stack. Test closed.");
                                    return;
                                }
                                Thread.sleep(10);
                            }
                        }
                    }
                    throw new IllegalStateException("incomplete TCP transport test");
                }
                NexusDatagramLink.Datagram datagram=NexusDatagramLink.openNative(address,localPort,remote);
                try(var link=adaptive?NexusDatagramLink.openAdaptive(datagram,shared,context,peerRole):
                        NexusDatagramLink.open(datagram,shared,context,peerRole)){
                    int kind=1;long next=0;
                    while(ctl.alive(stop)&&pair.same(roster(ctl.session(),room,self,host))&&System.nanoTime()-deadline<0){
                        var packet=link.poll();
                        if(packet!=null&&packet.kind>=1&&packet.kind<=3&&Arrays.equals(packet.payload,PAYLOAD))counts[packet.kind]++;
                        long now=System.nanoTime();
                        if(link.isReady()&&now-next>=0){
                            if(link.send(kind,PAYLOAD)){sent[kind]++;kind=kind%3+1;}
                            next=now+100_000_000L;
                        }
                        if(counts[1]>0&&counts[2]>0&&counts[3]>0&&sent[1]>1&&sent[2]>1&&sent[3]>1&&(!adaptive||link.feedbackCount()>0)){
                            if(completedAt==0)completedAt=now;
                            // Allow the other device to finish receiving its frames.
                            if(now-completedAt>=750_000_000L)break;
                        }
                        Thread.sleep(10);
                    }
                    if(completedAt!=0)status.accept("Authenticated private UDP v"+(adaptive?2:1)+
                            ": all three frame types received and sent."+(adaptive?" ACKs: "+link.feedbackCount()+
                            ", timeouts: "+link.lossCount()+", RTT estimate: "+link.rttMillis()+" ms.":"")+" Test lease closed.");
                }
            }finally{Arrays.fill(shared,(byte)0);}
            if(completedAt==0)throw new IllegalStateException("incomplete transport test");
            // Report on both devices separately; a successful local receive is
            // not proof that the other device also completed its test.
        }
    }
}

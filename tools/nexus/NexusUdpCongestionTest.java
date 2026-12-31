package com.dsrnative.app;

import java.nio.ByteBuffer;
import java.security.SecureRandom;
import java.util.ArrayList;
import java.util.Arrays;

/** Deterministic packet accounting and impairment plus actual localhost UDP. */
public final class NexusUdpCongestionTest {
    private static final long MS=1_000_000L;
    private static void check(boolean ok,String message){if(!ok)throw new AssertionError(message);}
    private static byte[] ack(long largest,long bits){
        return ByteBuffer.allocate(17).put((byte)0xA2).putLong(largest).putLong(bits).array();
    }
    private static byte[] key(){byte[] k=new byte[32];new SecureRandom().nextBytes(k);return k;}
    private static NexusHandshake.Context context(){
        return new NexusHandshake.Context("udp-room",NexusHandshake.newNonce(),"host","guest",
                NexusHandshake.newNonce(),NexusHandshake.newNonce());
    }
    private static void accounting(){
        var c=new NexusUdpCongestion(0);
        check(c.canSend(0),"first datagram allowed");
        c.sent(0,0);
        check(!c.canSend(100*MS),"no unconfirmed burst");
        check(!c.feedback(ack(9,1),50*MS),"future ACK rejected");
        check(!c.feedback(ack(0,3),50*MS),"bitmap below zero rejected");
        check(!c.feedback(ack(0,0),50*MS),"invalid bitmap rejected");
        check(!c.feedback(new byte[18],50*MS),"invalid length rejected");
        check(c.feedback(ack(0,1),60*MS),"valid ACK");
        check(c.acked()==1&&c.inFlight()==0&&c.rttNs()==60*MS&&c.window()==2,"RTT and window grow");
        check(!c.feedback(ack(0,1),65*MS)&&c.window()==2,"duplicate does not grow window");
        check(c.canSend(250*MS),"paced second send");c.sent(2,250*MS);
        check(!c.canSend(251*MS),"pacing blocks burst");
        check(c.canSend(281*MS),"second in flight");c.sent(4,281*MS);
        check(!c.canSend(350*MS),"in-flight cap");
        check(c.feedback(ack(4,5),360*MS)&&c.acked()==3&&c.inFlight()==0,"selective ACK over control gap");
        double before=c.window();
        check(c.canSend(410*MS),"send before timeout");c.sent(7,410*MS);
        long timeout=c.timeoutNs();
        c.tick(410*MS+timeout);
        check(c.lost()==1&&c.inFlight()==0&&c.window()<before&&c.timeoutNs()>=timeout,"loss halves window and backs off");
        check(!c.feedback(ack(7,1),410*MS+timeout+1),"late ACK cannot regrow lost flight");
        check(!c.canSend(411*MS+timeout),"post-loss backoff");
        long recover=410*MS+timeout+c.timeoutNs();
        check(c.canSend(recover),"eventual recovery probe");c.sent(8,recover);
        check(c.feedback(ack(8,1),recover+80*MS),"valid recovery ACK");
        check(!c.failed(),"recovered");
        c.localBlocked(recover+81*MS);
        check(!c.canSend(recover+82*MS),"local backpressure not rapid retry");

        var silence=new NexusUdpCongestion(0);long now=0;
        for(int i=0;i<3;i++){
            check(silence.canSend(now),"bounded retry");
            silence.sent(i,now);now+=silence.timeoutNs();silence.tick(now);
            now+=silence.timeoutNs();
        }
        check(silence.failed()&&!silence.canSend(now),"circuit breaker stops data without feedback");
    }
    private static void receiver(){
        var r=new NexusUdpCongestion.Receiver(0);
        check(r.due(0)==null,"no ACK when idle");
        r.received(9);r.received(7);r.received(9);
        check(Arrays.equals(r.due(0),ack(9,5)),"coalesced reordered selective ACK");
        r.attempted(0,true);
        check(r.due(100*MS)==null,"no ACK loop/repeat when idle");
        r.received(10);
        check(r.due(49*MS)==null,"ACK pacing");
        check(Arrays.equals(r.due(50*MS),ack(10,11)),"ACK bitmap retained");
        r.attempted(50*MS,false);
        check(r.due(99*MS)==null&&r.due(100*MS)!=null,"failed ACK retry bounded");
        r.received(80);
        check(Arrays.equals(r.due(100*MS),ack(80,1)),"bitmap fixed to 64 slots");
    }
    private static final class Clock {long now;}
    private static final class Flight {
        final long due;final byte[] wire;
        Flight(long due,byte[] wire){this.due=due;this.wire=wire;}
    }
    /** Local in-memory impairment only; all wire bytes use the real AEAD codec. */
    private static final class Sim implements NexusDatagramLink.Datagram {
        final Clock clock; final ArrayList<Flight> inbound=new ArrayList<>();
        Sim peer;boolean dropData,closed;int attempted,appSends,dropped;
        Sim(Clock clock){this.clock=clock;}
        public int send(byte[] packet){
            attempted++;
            boolean data=(packet[1]&255)!=NexusPacketCipher.CONTROL;
            if(data){appSends++;if(dropData){dropped++;return packet.length;}}
            if(peer.inbound.size()>=64)throw new AssertionError("unbounded simulation queue");
            // Alternate delays create reordering; this is not a real network measurement.
            long delay=attempted%3==0?70*MS:20*MS;
            peer.inbound.add(new Flight(clock.now+delay,packet.clone()));return packet.length;
        }
        public int receive(byte[] buffer){
            int idx=-1;long earliest=Long.MAX_VALUE;
            for(int i=0;i<inbound.size();i++){
                Flight f=inbound.get(i);if(f.due<=clock.now&&f.due<earliest){idx=i;earliest=f.due;}
            }
            if(idx<0)return 0;
            byte[] wire=inbound.remove(idx).wire;System.arraycopy(wire,0,buffer,0,wire.length);return wire.length;
        }
        public void close(){closed=true;inbound.clear();}
    }
    private static void impairment()throws Exception{
        Clock clock=new Clock();Sim a=new Sim(clock),b=new Sim(clock);a.peer=b;b.peer=a;
        byte[] k=key();var ctx=context();
        try(var host=NexusDatagramLink.open(a,k.clone(),ctx,NexusHandshake.Role.HOST,true,()->clock.now);
            var guest=NexusDatagramLink.open(b,k.clone(),ctx,NexusHandshake.Role.GUEST,true,()->clock.now)){
            long prior=0;int[] got=new int[2];byte[] payload={4,5};
            for(int ms=0;ms<=5000;ms+=10){
                clock.now=ms*MS;
                if(ms==1000){prior=host.feedbackCount();check(prior>0,"feedback before impairment");}
                a.dropData=ms>=1000&&ms<1500;
                if(host.poll()!=null)got[0]++;
                if(guest.poll()!=null)got[1]++;
                if(host.isReady())host.send(1,payload);
                if(guest.isReady())guest.send(2,payload);
            }
            check(host.isReady()&&guest.isReady(),"both stay authenticated");
            check(a.dropped>0&&host.lossCount()>0,"loss observed from real sealed packets");
            check(host.feedbackCount()>prior&&guest.feedbackCount()>0&&got[0]>0&&got[1]>0,"recovery and bidirectional delivery");
            check(a.appSends<=180&&b.appSends<=180,"adaptive pacing maximum");
            check(host.rttMillis()>0&&guest.rttMillis()>0,"measured round-trip feedback");
        }finally{Arrays.fill(k,(byte)0);}
        check(a.closed&&b.closed,"transport closed");
    }
    private static void realUdp()throws Exception{
        byte[] k=key();var ctx=context();int[] gotA=new int[4],gotB=new int[4];
        try(var a=new NexusDatagramLinkTest.Udp();var b=new NexusDatagramLinkTest.Udp()){
            a.connect(b);b.connect(a);
            try(var host=NexusDatagramLink.openAdaptive(a,k.clone(),ctx,NexusHandshake.Role.HOST);
                var guest=NexusDatagramLink.openAdaptive(b,k.clone(),ctx,NexusHandshake.Role.GUEST)){
                long deadline=System.nanoTime()+4_000_000_000L;int nextA=1,nextB=1;
                while(System.nanoTime()-deadline<0){
                    var x=host.poll();if(x!=null)gotA[x.kind]++;
                    var y=guest.poll();if(y!=null)gotB[y.kind]++;
                    if(host.isReady()&&nextA<=3&&host.send(nextA,new byte[]{1}))nextA++;
                    if(guest.isReady()&&nextB<=3&&guest.send(nextB,new byte[]{1}))nextB++;
                    if(host.feedbackCount()==3&&guest.feedbackCount()==3)break;
                    Thread.sleep(2);
                }
                for(int i=1;i<=3;i++)check(gotA[i]==1&&gotB[i]==1,"all three adaptive UDP kinds");
                check(host.feedbackCount()==3&&guest.feedbackCount()==3,"real feedback acknowledged exactly once");
                // Replay and modified ACK ciphertext must not create new feedback.
                byte[] replay=b.last.clone();b.channel.write(ByteBuffer.wrap(replay));
                replay[replay.length-1]^=1;b.channel.write(ByteBuffer.wrap(replay));
                for(int i=0;i<10;i++){host.poll();guest.poll();Thread.sleep(2);}
                check(host.feedbackCount()==3&&guest.feedbackCount()==3,"replayed/tampered wire not counted");
            }
        }finally{Arrays.fill(k,(byte)0);}
    }
    private static void modeMismatch()throws Exception{
        Clock clock=new Clock();Sim a=new Sim(clock),b=new Sim(clock);a.peer=b;b.peer=a;
        String n1=NexusHandshake.newNonce(),n2=NexusHandshake.newNonce(),link=NexusHandshake.newNonce();
        var v1=new NexusHandshake.Context("room",NexusUdpCongestion.boundLink(link,false),"host","guest",n1,n2);
        var v2=new NexusHandshake.Context("room",NexusUdpCongestion.boundLink(link,true),"host","guest",n1,n2);
        byte[] k=key();
        try(var host=NexusDatagramLink.open(a,k.clone(),v2,NexusHandshake.Role.HOST,true,()->clock.now);
            var guest=NexusDatagramLink.open(b,k.clone(),v1,NexusHandshake.Role.GUEST,false,()->clock.now)){
            for(int ms=0;ms<1000;ms+=10){clock.now=ms*MS;host.poll();guest.poll();}
            check(!host.isReady()&&!guest.isReady(),"asymmetric negotiated modes fail closed");
        }finally{Arrays.fill(k,(byte)0);}
    }
    public static void main(String[] args)throws Exception{
        accounting();receiver();impairment();realUdp();modeMismatch();
        System.out.println("Nexus UDP v2: ledger/pacing/RTT, malformed/duplicate ACK, loss/backoff/circuit-breaker, reordered simulated traffic and real bidirectional UDP feedback passed");
    }
}

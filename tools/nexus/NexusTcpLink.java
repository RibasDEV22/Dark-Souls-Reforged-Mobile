package com.dsrnative.app;

import com.dsrnative.nexus.NativeNode;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.security.GeneralSecurityException;
import java.security.MessageDigest;
import java.util.Arrays;
import java.util.function.BooleanSupplier;
import java.util.function.LongSupplier;

/** One private authenticated stream. TCP handles retransmission/congestion;
 * bounded application framing and fail-closed peer proof use fresh AEAD keys. */
final class NexusTcpLink implements AutoCloseable {
    interface Stream extends AutoCloseable {
        int write(byte[] data,int offset,int length)throws IOException;
        int read(byte[] data,int offset,int length)throws IOException;
        void close();
    }
    private static final int MAX=NexusPacketCipher.MAX_PACKET,MIN=NexusPacketCipher.HEADER+NexusPacketCipher.TAG;
    private static final long CONNECT_NS=3_000_000_000L,PROOF_NS=3_000_000_000L,FRAME_NS=2_000_000_000L,
            MAX_LEASE_NS=8_000_000_000L,PACE_NS=20_000_000L;
    /** A separate cryptographic context; no reuse of UDP directional nonces/keys. */
    static String boundLink(String link){return link+":tcp1";}
    static Stream openNative(byte[] peer,int localPort,int remotePort,boolean host,long leaseDeadline,
                             BooleanSupplier allowed)throws Exception{
        long now=System.nanoTime(),end=now+Math.min(CONNECT_NS,leaseDeadline-now);
        int attempts=0;
        while(allowed.getAsBoolean()&&System.nanoTime()-end<0&&attempts++<8){
            long handle=NativeNode.openTcp(peer,localPort,remotePort,host);
            if(handle>0){
                boolean handed=false;
                try{
                    while(allowed.getAsBoolean()&&System.nanoTime()-end<0){
                        int state=NativeNode.pollTcp(handle);
                        if(state<0)break;
                        if(state==1){
                            handed=true;
                            return new Stream(){
                                public int write(byte[] data,int offset,int length){return NativeNode.sendTcp(handle,data,offset,length);}
                                public int read(byte[] data,int offset,int length){return NativeNode.receiveTcp(handle,data,offset,length);}
                                public void close(){NativeNode.closeTcp(handle);}
                            };
                        }
                        Thread.sleep(25);
                    }
                }finally{if(!handed)NativeNode.closeTcp(handle);}
            }
            if(host)break; // listener is not reopened; retry only before guest establishes any stream
            Thread.sleep(150);
        }
        throw new IOException("private TCP connection unavailable");
    }
    private final Stream stream;
    private final NexusPacketCipher cipher;
    private final byte[] ownProof,peerProof,rx=new byte[MAX],prefix=new byte[2],tx=new byte[MAX+2];
    private final LongSupplier clock;
    private final LongSupplier deadline;
    private final long started;
    private int rxPrefix,rxLength,rxUsed,txLength,txUsed;
    private long rxStarted,txStarted,nextData,nextRx;
    private boolean sentProof,peerVerified,closed;

    static NexusTcpLink open(Stream stream,byte[] key,NexusHandshake.Context context,NexusHandshake.Role role,
                             long deadline)throws GeneralSecurityException{
        return open(stream,key,context,role,deadline,System::nanoTime);
    }
    static NexusTcpLink open(Stream stream,byte[] key,NexusHandshake.Context context,NexusHandshake.Role role,
                             long deadline,LongSupplier clock)throws GeneralSecurityException{
        return openWithDeadline(stream,key,context,role,()->deadline,clock);
    }
    static NexusTcpLink openRenewable(Stream stream,byte[] key,NexusHandshake.Context context,NexusHandshake.Role role,
                                      NexusRenewableLease lease)throws GeneralSecurityException{
        if(lease==null){
            if(key!=null)Arrays.fill(key,(byte)0);
            if(stream!=null)stream.close();
            throw new IllegalArgumentException("missing renewable lease");
        }
        return openWithDeadline(stream,key,context,role,lease::deadline,lease.clock());
    }
    private static NexusTcpLink openWithDeadline(Stream stream,byte[] key,NexusHandshake.Context context,NexusHandshake.Role role,
                                      LongSupplier deadline,LongSupplier clock)throws GeneralSecurityException{
        byte[] tx=null,rx=null,hp=null,gp=null;
        try{
            if(stream==null||role==null||clock==null)throw new IllegalArgumentException("invalid TCP link");
            long now=clock.getAsLong();
            long until=deadline.getAsLong();
            if(until-now<=0||until-now>MAX_LEASE_NS)throw new IllegalArgumentException("invalid TCP lease");
            tx=NexusHandshake.derive(key,context,role==NexusHandshake.Role.HOST?NexusHandshake.Purpose.HOST_TX:NexusHandshake.Purpose.GUEST_TX);
            rx=NexusHandshake.derive(key,context,role==NexusHandshake.Role.HOST?NexusHandshake.Purpose.GUEST_TX:NexusHandshake.Purpose.HOST_TX);
            hp=NexusHandshake.derive(key,context,NexusHandshake.Purpose.HOST_PROOF);
            gp=NexusHandshake.derive(key,context,NexusHandshake.Purpose.GUEST_PROOF);
            byte[] h=NexusHandshake.makeProof(hp,context,NexusHandshake.Role.HOST).getBytes(StandardCharsets.US_ASCII);
            byte[] g=NexusHandshake.makeProof(gp,context,NexusHandshake.Role.GUEST).getBytes(StandardCharsets.US_ASCII);
            return new NexusTcpLink(stream,new NexusPacketCipher(tx,rx),role==NexusHandshake.Role.HOST?h:g,
                    role==NexusHandshake.Role.HOST?g:h,deadline,now,clock);
        }catch(GeneralSecurityException|RuntimeException e){if(stream!=null)stream.close();throw e;}
        finally{for(byte[] k:new byte[][]{key,tx,rx,hp,gp})if(k!=null)Arrays.fill(k,(byte)0);}
    }
    private NexusTcpLink(Stream stream,NexusPacketCipher cipher,byte[] ownProof,byte[] peerProof,
                         LongSupplier deadline,long now,LongSupplier clock){
        this.stream=stream;this.cipher=cipher;this.ownProof=ownProof;this.peerProof=peerProof;
        this.deadline=deadline;this.clock=clock;started=nextData=now;
    }
    boolean isReady(){return sentProof&&peerVerified&&!closed;}
    boolean idle(){return !closed&&txLength==0;}
    private void check(long now)throws IOException{
        if(closed||now-deadline.getAsLong()>=0||(!isReady()&&now-started>=PROOF_NS)||
                (txLength!=0&&now-txStarted>=FRAME_NS)||
                ((rxPrefix!=0||rxLength!=0)&&now-rxStarted>=FRAME_NS))
            throw new IOException("TCP link or frame expired");
    }
    private void queue(int kind,byte[] payload,long now)throws GeneralSecurityException{
        if(txLength!=0)throw new IllegalStateException("TCP queue occupied");
        byte[] wire=cipher.seal(kind,payload);
        tx[0]=(byte)(wire.length>>>8);tx[1]=(byte)wire.length;
        System.arraycopy(wire,0,tx,2,wire.length);
        txLength=wire.length+2;txUsed=0;txStarted=now;
        Arrays.fill(wire,(byte)0);
    }
    private void flush()throws IOException{
        if(txLength==0)return;
        int count=stream.write(tx,txUsed,txLength-txUsed);
        if(count<0||count>txLength-txUsed)throw new IOException("TCP write failed");
        txUsed+=count;
        if(txUsed==txLength){
            Arrays.fill(tx,(byte)0);txLength=txUsed=0;
            if(!sentProof)sentProof=true; // first record is always the one-time proof
        }
    }
    private NexusPacketCipher.Packet receive(long now)throws IOException,GeneralSecurityException{
        if(rxPrefix<2){
            int count=stream.read(prefix,rxPrefix,2-rxPrefix);
            if(count<0||count>2-rxPrefix)throw new IOException("TCP read failed");
            if(count==0)return null;
            if(rxPrefix==0)rxStarted=now;
            rxPrefix+=count;
            if(rxPrefix==2){
                rxLength=((prefix[0]&255)<<8)|(prefix[1]&255);
                if(rxLength<MIN||rxLength>MAX)throw new IOException("invalid TCP record length");
            }
            return null;
        }
        int count=stream.read(rx,rxUsed,rxLength-rxUsed);
        if(count<0||count>rxLength-rxUsed)throw new IOException("TCP read failed");
        rxUsed+=count;
        if(rxUsed!=rxLength)return null;
        byte[] wire=Arrays.copyOf(rx,rxLength);
        Arrays.fill(rx,0,rxLength,(byte)0);rxUsed=rxLength=rxPrefix=0;
        NexusPacketCipher.Packet packet=cipher.open(wire);
        if(packet==null||packet.sequence!=nextRx++){
            if(packet!=null)Arrays.fill(packet.payload,(byte)0);
            throw new IOException("invalid or out-of-order TCP record");
        }
        if(!peerVerified){
            boolean ok=packet.kind==NexusPacketCipher.CONTROL&&MessageDigest.isEqual(packet.payload,peerProof);
            Arrays.fill(packet.payload,(byte)0);
            if(!ok)throw new IOException("invalid TCP peer proof");
            peerVerified=true;return null;
        }
        if(packet.kind==NexusPacketCipher.CONTROL){
            Arrays.fill(packet.payload,(byte)0);throw new IOException("unexpected TCP control");
        }
        if(!sentProof){Arrays.fill(packet.payload,(byte)0);throw new IOException("TCP data before mutual proof");}
        return packet;
    }
    /** At most one bounded read/write per worker tick. No retransmission or unbounded queue. */
    NexusPacketCipher.Packet poll()throws IOException,GeneralSecurityException{
        long now=clock.getAsLong();
        try{
            check(now);
            if(!sentProof&&txLength==0)queue(NexusPacketCipher.CONTROL,ownProof,now);
            flush();
            return receive(now);
        }catch(IOException|GeneralSecurityException|RuntimeException e){close();throw e;}
    }
    /** True = accepted into the single pending record, not a peer-delivery acknowledgment. */
    boolean send(int kind,byte[] payload)throws IOException,GeneralSecurityException{
        if(kind<NexusPacketCipher.GAMEPLAY||kind>NexusPacketCipher.TEXT||payload==null||payload.length>NexusPacketCipher.MAX_PAYLOAD)
            throw new IllegalArgumentException("invalid TCP application record");
        long now=clock.getAsLong();
        try{
            check(now);
            if(!isReady()||!idle()||now-nextData<0)return false;
            queue(kind,payload,now);nextData=now+PACE_NS;return true;
        }catch(IOException|GeneralSecurityException|RuntimeException e){close();throw e;}
    }
    @Override public void close(){
        if(closed)return;closed=true;
        try{stream.close();}finally{
            cipher.close();Arrays.fill(tx,(byte)0);Arrays.fill(rx,(byte)0);Arrays.fill(prefix,(byte)0);
            Arrays.fill(ownProof,(byte)0);Arrays.fill(peerProof,(byte)0);txLength=txUsed=rxLength=rxUsed=rxPrefix=0;
        }
    }
}

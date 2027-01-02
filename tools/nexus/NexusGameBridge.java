package com.dsrnative.app;

import java.io.IOException;
import java.nio.ByteBuffer;
import java.security.GeneralSecurityException;
import java.util.Arrays;
import java.util.function.LongSupplier;

/** Experimental TCP-only, worker-owned tunnel for complete existing D7 frames.
 * No gameplay dispatch, application ACK emulation, or UDP reliability claims.
 * The surrounding control lease and authorization remain mandatory. */
final class NexusGameBridge implements AutoCloseable {
    private static final int MAGIC=0x4e,VERSION=1,HEADER=10;
    static final int CHUNK=NexusPacketCipher.MAX_PAYLOAD-HEADER;
    private static final int MAX=AdaptiveFrameWire.MAX_FRAME;
    private static final long MESSAGE_NS=2_000_000_000L;
    private static final int LAST_ID=(int)NexusPacketCipher.PACKET_LIMIT;
    interface Transport extends AutoCloseable {
        boolean ready();
        boolean idle();
        boolean send(byte[] payload)throws IOException,GeneralSecurityException;
        NexusPacketCipher.Packet poll()throws IOException,GeneralSecurityException;
        void close();
    }

    static String boundLink(String tcpLink){return tcpLink+":gf1";}
    static NexusGameBridge open(NexusTcpLink stream){
        if(stream==null)throw new IllegalArgumentException("missing TCP link");
        return new NexusGameBridge(new Transport(){
            public boolean ready(){return stream.isReady();}
            public boolean idle(){return stream.idle();}
            public boolean send(byte[] payload)throws IOException,GeneralSecurityException{
                return stream.send(NexusPacketCipher.GAMEPLAY,payload);
            }
            public NexusPacketCipher.Packet poll()throws IOException,GeneralSecurityException{return stream.poll();}
            public void close(){stream.close();}
        },System::nanoTime);
    }

    private final Transport transport;
    private final LongSupplier clock;
    private byte[] tx,rx;
    private int nextTx=1,nextRx=1,txIndex,rxIndex;
    private long txStarted,rxStarted;
    private boolean closed;

    // Package-local clock/transport seam for deterministic fault tests.
    NexusGameBridge(Transport transport,LongSupplier clock){
        if(transport==null||clock==null)throw new IllegalArgumentException("missing bridge transport");
        this.transport=transport;this.clock=clock;
    }
    private static int fragments(int length){return (length+CHUNK-1)/CHUNK;}
    boolean ready(){return !closed&&transport.ready();}
    boolean idle(){return !closed&&tx==null&&transport.idle();}
    private void check(long now)throws IOException{
        if(closed||tx!=null&&now-txStarted>=MESSAGE_NS||rx!=null&&now-rxStarted>=MESSAGE_NS){
            close();throw new IOException("game frame bridge expired");
        }
    }
    /** Accept one complete frame; a true result is local queue acceptance, not delivery. */
    boolean offer(byte[] frame)throws IOException{
        if(!AdaptiveFrameWire.valid(frame))throw new IllegalArgumentException("invalid D7 frame");
        long now=clock.getAsLong();check(now);
        if(!ready()||!idle())return false;
        if(nextTx>LAST_ID){close();throw new IOException("fresh bridge required");}
        tx=frame.clone();txIndex=0;txStarted=now;return true;
    }
    private void advance()throws IOException,GeneralSecurityException{
        if(tx==null||!transport.ready()||!transport.idle())return;
        int count=fragments(tx.length);
        if(txIndex==count){
            Arrays.fill(tx,(byte)0);tx=null;txIndex=0;nextTx++;return;
        }
        int offset=txIndex*CHUNK,length=Math.min(CHUNK,tx.length-offset);
        byte[] piece=ByteBuffer.allocate(HEADER+length).put((byte)MAGIC).put((byte)VERSION)
                .putInt(nextTx).putShort((short)tx.length).put((byte)txIndex).put((byte)count)
                .put(tx,offset,length).array();
        try{if(transport.send(piece))txIndex++;}finally{Arrays.fill(piece,(byte)0);}
    }
    private byte[] receive(NexusPacketCipher.Packet packet,long now)throws IOException{
        byte[] piece=packet.payload;
        try{
            if(!transport.ready()||packet.kind!=NexusPacketCipher.GAMEPLAY||
                    piece.length<=HEADER||piece.length>NexusPacketCipher.MAX_PAYLOAD)
                throw new IOException("invalid game fragment");
            ByteBuffer b=ByteBuffer.wrap(piece);
            int magic=b.get()&255,version=b.get()&255,id=b.getInt(),total=b.getShort()&65535,index=b.get()&255,count=b.get()&255;
            if(magic!=MAGIC||version!=VERSION||id!=nextRx||id>LAST_ID||total<AdaptiveFrameWire.HEADER||
                    total>MAX||count!=fragments(total)||index>=count||index!=rxIndex||
                    b.remaining()!=Math.min(CHUNK,total-index*CHUNK))
                throw new IOException("invalid game fragment metadata");
            if(rx==null){
                if(index!=0)throw new IOException("missing first fragment");
                rx=new byte[total];rxStarted=now;
            }else if(rx.length!=total)throw new IOException("changed game frame length");
            b.get(rx,index*CHUNK,b.remaining());rxIndex++;
            if(rxIndex!=count)return null;
            if(!AdaptiveFrameWire.valid(rx))throw new IOException("invalid reassembled D7 frame");
            byte[] complete=rx;rx=null;rxIndex=0;nextRx++;return complete;
        }finally{Arrays.fill(piece,(byte)0);}
    }
    /** One bounded transport poll and at most one send attempt per worker tick. */
    byte[] poll()throws IOException,GeneralSecurityException{
        byte[] complete=null;
        try{
            long now=clock.getAsLong();check(now);
            NexusPacketCipher.Packet packet=transport.poll();
            if(packet!=null)complete=receive(packet,now);
            advance();return complete;
        }catch(IOException|GeneralSecurityException|RuntimeException e){
            if(complete!=null)Arrays.fill(complete,(byte)0);
            close();throw e;
        }
    }
    @Override public void close(){
        if(closed)return;closed=true;
        try{transport.close();}finally{
            if(tx!=null)Arrays.fill(tx,(byte)0);
            if(rx!=null)Arrays.fill(rx,(byte)0);
            tx=rx=null;txIndex=rxIndex=0;
        }
    }
}

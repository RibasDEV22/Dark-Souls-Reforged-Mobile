package com.dsrnative.app;

import java.nio.ByteBuffer;
import java.util.Arrays;

/**
 * Bounded worker-owned experimental UDP feedback (not a standardized congestion
 * algorithm). No retransmission or unbounded queue. Every data packet is
 * accounted for once; only authenticated link CONTROL frames enter feedback().
 */
final class NexusUdpCongestion {
    static final int ACK_BYTES=17, ACK_TYPE=0xA2, MAX_IN_FLIGHT=16;
    private static final long NS=1_000_000_000L, INITIAL_RTO=NS, MIN_RTO=250_000_000L, MAX_RTO=4*NS;
    private static final long ACK_INTERVAL=50_000_000L, MIN_PACING=28_000_000L;
    private final long[] seq=new long[MAX_IN_FLIGHT], sent=new long[MAX_IN_FLIGHT];
    private long highestSent=-1,lossEpochEnd=-1,nextData,srtt,rttVar,backoff,acked,lost,minRtt;
    private double window=1;
    private int inFlight,lossRounds;

    // Bind negotiated v2 to its own HKDF/proof domain via the existing context.
    static String boundLink(String link,boolean adaptive){return adaptive?link+":udp2":link;}

    NexusUdpCongestion(long now){
        Arrays.fill(seq,-1);nextData=now;
    }
    int inFlight(){return inFlight;}
    double window(){return window;}
    long rttNs(){return srtt;}
    long acked(){return acked;}
    long lost(){return lost;}
    boolean failed(){return lossRounds>=3;}
    long timeoutNs(){
        long base=srtt==0?INITIAL_RTO:Math.max(MIN_RTO,Math.min(MAX_RTO,srtt+4*rttVar+ACK_INTERVAL));
        return Math.max(base,backoff);
    }
    private long pacingNs(){
        if(srtt==0)return 250_000_000L;
        long queue=Math.max(0,srtt-minRtt);
        return Math.max(MIN_PACING,(long)((srtt+Math.min(queue,srtt))/window));
    }
    void tick(long now){
        long timeout=timeoutNs();
        long newestLoss=-1;
        for(int i=0;i<seq.length;i++){
            if(seq[i]>=0&&now>=sent[i]&&now-sent[i]>=timeout){
                newestLoss=Math.max(newestLoss,seq[i]);seq[i]=-1;inFlight--;lost++;
            }
        }
        if(newestLoss>lossEpochEnd){
            // One multiplicative decrease per flight, not per staggered timeout.
            lossEpochEnd=highestSent;
            lossRounds++;
            window=Math.max(1,window/2);
            backoff=Math.min(MAX_RTO,timeout*2);
            delay(now,Math.max(pacingNs(),backoff/2));
        }
    }
    private void delay(long now,long time){
        if(nextData-now<time)nextData=now+time;
    }
    boolean canSend(long now){
        tick(now);
        return !failed()&&inFlight<(int)window&&now-nextData>=0;
    }
    void sent(long sequence,long now){
        if(sequence<0||sequence<=highestSent||sequence>=NexusPacketCipher.PACKET_LIMIT||inFlight>=MAX_IN_FLIGHT)
            throw new IllegalStateException("invalid congestion send accounting");
        for(int i=0;i<seq.length;i++)if(seq[i]<0){
            seq[i]=sequence;sent[i]=now;highestSent=sequence;inFlight++;
            delay(now,pacingNs());return;
        }
        throw new IllegalStateException("congestion ledger full");
    }
    void localBlocked(long now){
        window=Math.max(1,window/2);
        delay(now,Math.max(100_000_000L,pacingNs()));
    }
    /** A selective bitmap acknowledges data only, never proof/ACK control frames. */
    boolean feedback(byte[] payload,long now){
        if(payload==null||payload.length!=ACK_BYTES)return false;
        ByteBuffer b=ByteBuffer.wrap(payload);
        if((b.get()&255)!=ACK_TYPE)return false;
        long largest=b.getLong(),bits=b.getLong();
        if(largest<0||largest>highestSent||(bits&1L)==0)return false;
        // Bits beyond sequence zero are malformed. Never allocate from peer data.
        if(largest<63&&(bits>>>(int)(largest+1))!=0)return false;
        long sample=0,newest=-1;
        int count=0;
        for(int i=0;i<seq.length;i++)if(seq[i]>=0){
            long d=largest-seq[i];
            if(d>=0&&d<64&&(bits&(1L<<(int)d))!=0){
                long elapsed=now-sent[i];
                if(seq[i]>newest&&elapsed>=0){newest=seq[i];sample=Math.max(1_000_000L,Math.min(MAX_RTO,elapsed));}
                seq[i]=-1;inFlight--;acked++;count++;
            }
        }
        if(count==0)return false; // duplicate/stale/unmatched ACK cannot increase rate
        if(sample>0){
            if(minRtt==0||sample<minRtt)minRtt=sample;
            else minRtt+=Math.max(0,(sample-minRtt)/1024);
            if(srtt==0){srtt=sample;rttVar=sample/2;}
            else{rttVar=(3*rttVar+Math.abs(srtt-sample))/4;srtt=(7*srtt+sample)/8;}
        }
        // Delayed ACKs from the lost flight must not erase congestion backoff.
        final boolean recovered=newest>lossEpochEnd;
        if(!failed()&&recovered){backoff=0;lossRounds=0;}
        // Avoid increasing the flight window while measured queueing is high.
        if(!failed()&&recovered&&srtt>0&&srtt-minRtt<=Math.max(25_000_000L,minRtt/2))
            for(int i=0;i<count;i++)window=Math.min(MAX_IN_FLIGHT,window+1/window);
        return true;
    }

    /**
     * Bounded receiver state. Only authenticated application packets count.
     * Acknowledgements are coalesced, capped at 20/s, never ACKed themselves.
     */
    static final class Receiver {
        private long largest=-1,bits,nextAck;
        private boolean dirty;
        Receiver(long now){nextAck=now;}
        void received(long sequence){
            if(sequence<0||sequence>=NexusPacketCipher.PACKET_LIMIT)return;
            if(sequence>largest){
                long delta=sequence-largest;
                bits=delta>=64?1:(bits<<(int)delta)|1;largest=sequence;dirty=true;
            }else{
                long d=largest-sequence;
                if(d<64&&(bits&(1L<<(int)d))==0){bits|=1L<<(int)d;dirty=true;}
            }
        }
        byte[] due(long now){
            if(!dirty||now-nextAck<0)return null;
            return ByteBuffer.allocate(ACK_BYTES).put((byte)ACK_TYPE).putLong(largest).putLong(bits).array();
        }
        void attempted(long now,boolean delivered){
            nextAck=now+ACK_INTERVAL;
            if(delivered)dirty=false;
        }
    }
}

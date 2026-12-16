package com.dsrnative.app;

import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.util.Arrays;
import java.util.function.IntSupplier;
import java.util.function.LongSupplier;

/** Finite synthetic D7 exchange; never invokes a game/RNM handler. */
final class NexusGameDiagnostic {
    interface Current { boolean allowed()throws Exception; }

    static byte[][] frames(boolean host){return frames(host,0);}
    static byte[][] frames(boolean host,int round){
        char marker=host?'H':'G';
        String prefix="{\"diagnostic\":\""+(round==0?"":round+":"),suffix="\"}";
        String json=prefix+String.valueOf(marker).repeat(AdaptiveFrameWire.MAX-prefix.length()-suffix.length())+suffix;
        byte[] packed=new byte[3000];Arrays.fill(packed,(byte)marker);if(round!=0)packed[0]=(byte)round;
        int base=round*3;
        return new byte[][]{
                AdaptiveFrameWire.data(json.getBytes(StandardCharsets.US_ASCII),true,0,base+1),
                AdaptiveFrameWire.data(packed,false,2,base+1),
                AdaptiveFrameWire.control(AdaptiveFrameWire.ACK,base+1),
                AdaptiveFrameWire.control(AdaptiveFrameWire.PING,base+2),
                AdaptiveFrameWire.control(AdaptiveFrameWire.PONG,base+2)
        };
    }

    static void run(NexusGameBridge bridge,boolean host,long deadline,Current current)throws Exception{
        runRounds(bridge,host,1,()->0,()->deadline,current);
    }
    static void runRenewable(NexusGameBridge bridge,boolean host,NexusRenewableLease lease,Current current)throws Exception{
        runRounds(bridge,host,4,lease::sequence,lease::deadline,current);
    }
    private static void runRounds(NexusGameBridge bridge,boolean host,int rounds,IntSupplier sequence,LongSupplier deadline,Current current)throws Exception{
        byte[][][] send=new byte[rounds][][],expect=new byte[rounds][][];
        for(int i=0;i<rounds;i++){send[i]=frames(host,i);expect[i]=frames(!host,i);}
        final int per=send[0].length,total=per*rounds;
        int sent=0,received=0;
        while(current.allowed()&&System.nanoTime()-deadline.getAsLong()<0){
            byte[] frame=bridge.poll();
            if(frame!=null){
                try{
                    if(received>=total||!Arrays.equals(frame,expect[received/per][received%per]))
                        throw new IOException("game frame diagnostic mismatch");
                    // A future-epoch frame may race ahead of its WSS reply.
                    // It is only synthetic, within the still-valid old lease,
                    // and cannot trigger any gameplay side effects.
                    received++;
                }finally{Arrays.fill(frame,(byte)0);}
            }
            if(sent<total&&sent/per<=sequence.getAsInt()&&bridge.ready()&&bridge.offer(send[sent/per][sent%per]))sent++;
            if(sent==total&&received==total&&sequence.getAsInt()>=rounds-1&&bridge.idle()){
                if(!current.allowed()||System.nanoTime()-deadline.getAsLong()>=0)
                    throw new IOException("control or lease lost");
                return;
            }
            Thread.sleep(5);
        }
        throw new IOException("incomplete game frame diagnostic");
    }
    private NexusGameDiagnostic(){}
}

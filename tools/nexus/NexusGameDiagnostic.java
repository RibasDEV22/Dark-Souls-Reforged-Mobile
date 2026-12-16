package com.dsrnative.app;

import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.util.Arrays;

/** Finite synthetic D7 exchange; never invokes a game/RNM handler. */
final class NexusGameDiagnostic {
    interface Current { boolean allowed()throws Exception; }

    static byte[][] frames(boolean host){
        char marker=host?'H':'G';
        String prefix="{\"diagnostic\":\"",suffix="\"}";
        String json=prefix+String.valueOf(marker).repeat(AdaptiveFrameWire.MAX-prefix.length()-suffix.length())+suffix;
        byte[] packed=new byte[3000];Arrays.fill(packed,(byte)marker);
        return new byte[][]{
                AdaptiveFrameWire.data(json.getBytes(StandardCharsets.US_ASCII),true,0,1),
                AdaptiveFrameWire.data(packed,false,2,1),
                AdaptiveFrameWire.control(AdaptiveFrameWire.ACK,1),
                AdaptiveFrameWire.control(AdaptiveFrameWire.PING,2),
                AdaptiveFrameWire.control(AdaptiveFrameWire.PONG,2)
        };
    }

    static void run(NexusGameBridge bridge,boolean host,long deadline,Current current)throws Exception{
        byte[][] send=frames(host),expect=frames(!host);
        int sent=0,received=0;
        while(current.allowed()&&System.nanoTime()-deadline<0){
            byte[] frame=bridge.poll();
            if(frame!=null){
                try{
                    if(received>=expect.length||!Arrays.equals(frame,expect[received]))
                        throw new IOException("game frame diagnostic mismatch");
                    received++;
                }finally{Arrays.fill(frame,(byte)0);}
            }
            if(sent<send.length&&bridge.ready()&&bridge.offer(send[sent]))sent++;
            if(sent==send.length&&received==expect.length&&bridge.idle()){
                if(!current.allowed()||System.nanoTime()-deadline>=0)
                    throw new IOException("control or lease lost");
                return;
            }
            Thread.sleep(5);
        }
        throw new IOException("incomplete game frame diagnostic");
    }
    private NexusGameDiagnostic(){}
}

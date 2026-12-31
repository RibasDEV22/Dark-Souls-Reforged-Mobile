package com.dsrnative.app;

import java.nio.ByteBuffer;

/** Existing D7 transport envelope, shared without introducing a second gameplay codec.
 * Payload semantics remain with the established multiplayer receiver. */
final class AdaptiveFrameWire {
    static final int MAX=8192, HEADER=8, MAX_FRAME=MAX+HEADER, MAGIC=0xD7;
    static final int DATA=0, ACK=1, PING=2, PONG=3;

    static byte[] control(int kind,int seq){
        return ByteBuffer.allocate(HEADER).put((byte)0).put((byte)MAGIC)
                .put((byte)kind).put((byte)0).putInt(seq).array();
    }
    static byte[] data(byte[] payload,boolean reliable,int flags,int seq){
        return ByteBuffer.allocate(HEADER+payload.length).put((byte)(reliable?0:1))
                .put((byte)MAGIC).put((byte)DATA).put((byte)flags).putInt(seq).put(payload).array();
    }
    /** Validate only the envelope. Do not decompress, parse JSON or authorize a message here. */
    static boolean valid(byte[] frame){
        if(frame==null||frame.length<HEADER||frame.length>MAX_FRAME||
                (frame[0]!=0&&frame[0]!=1)||frame[1]!=(byte)MAGIC)return false;
        boolean reliable=frame[0]==0;
        int kind=frame[2]&255,flags=frame[3]&255,seq=ByteBuffer.wrap(frame).getInt(4);
        if(seq<=0)return false;
        if(kind==DATA)return frame.length>HEADER&&flags<=3&&(!reliable||(flags&2)==0);
        return reliable&&frame.length==HEADER&&flags==0&&(kind==ACK||kind==PING||kind==PONG);
    }

    private AdaptiveFrameWire(){}
}

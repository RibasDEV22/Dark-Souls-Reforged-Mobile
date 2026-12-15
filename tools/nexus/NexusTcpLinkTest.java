package com.dsrnative.app;

import java.io.IOException;
import java.net.InetAddress;
import java.net.InetSocketAddress;
import java.nio.ByteBuffer;
import java.nio.channels.ServerSocketChannel;
import java.nio.channels.SocketChannel;
import java.security.SecureRandom;
import java.util.Arrays;

public final class NexusTcpLinkTest {
    private static final long MS=1_000_000;
    private static void check(boolean ok,String why){if(!ok)throw new AssertionError(why);}
    private static byte[] key(){byte[] k=new byte[32];new SecureRandom().nextBytes(k);return k;}
    private static NexusHandshake.Context context(){
        return new NexusHandshake.Context("tcp-room",NexusTcpLink.boundLink(NexusHandshake.newNonce()),"host","guest",
                NexusHandshake.newNonce(),NexusHandshake.newNonce());
    }
    private static final class Socket implements NexusTcpLink.Stream {
        final SocketChannel channel;int writes,reads;
        Socket(SocketChannel c)throws Exception{channel=c;channel.configureBlocking(false);}
        public int write(byte[] b,int offset,int length)throws IOException{
            if(++writes%7==0)return 0; // deterministic would-block and short sends on real TCP
            return channel.write(ByteBuffer.wrap(b,offset,Math.min(length,13)));
        }
        public int read(byte[] b,int offset,int length)throws IOException{
            if(++reads%5==0)return 0;
            return channel.read(ByteBuffer.wrap(b,offset,Math.min(length,9)));
        }
        public void close(){try{channel.close();}catch(IOException e){throw new AssertionError(e);}}
    }
    private static void realTcp()throws Exception{
        byte[] k=key();var ctx=context();
        try(var listener=ServerSocketChannel.open()){
            listener.bind(new InetSocketAddress(InetAddress.getLoopbackAddress(),0));
            try(var c=SocketChannel.open(listener.getLocalAddress());var d=listener.accept()){
                Socket a=new Socket(c),b=new Socket(d);
                long deadline=System.nanoTime()+8_000_000_000L;
                byte[] hk=k.clone(),gk=k.clone();
                try(var host=NexusTcpLink.open(a,hk,ctx,NexusHandshake.Role.HOST,deadline);
                    var guest=NexusTcpLink.open(b,gk,ctx,NexusHandshake.Role.GUEST,deadline)){
                    check(Arrays.equals(hk,new byte[32])&&Arrays.equals(gk,new byte[32]),"keys consumed");
                    check(!host.send(1,new byte[]{1}),"no app records before proof");
                    int nextA=1,nextB=1;int[] recA=new int[4],recB=new int[4];
                    while(System.nanoTime()-deadline<0){
                        var x=host.poll();var y=guest.poll();
                        if(x!=null){check(x.payload.length==1152&&x.payload[0]==(byte)x.kind,"host record integrity");recA[x.kind]++;}
                        if(y!=null){check(y.payload.length==1152&&y.payload[0]==(byte)y.kind,"guest record integrity");recB[y.kind]++;}
                        if(host.isReady()&&nextA<=3){
                            byte[] p=new byte[1152];Arrays.fill(p,(byte)nextA);
                            if(host.send(nextA,p)){
                                check(!host.send(nextA,p),"one queued record only");nextA++;
                            }
                        }
                        if(guest.isReady()&&nextB<=3){
                            byte[] p=new byte[1152];Arrays.fill(p,(byte)nextB);
                            if(guest.send(nextB,p))nextB++;
                        }
                        if(recA[3]==1&&recB[3]==1&&host.idle()&&guest.idle())break;
                        Thread.sleep(1);
                    }
                    for(int i=1;i<=3;i++)check(recA[i]==1&&recB[i]==1,"all real TCP frame kinds delivered once");
                    check(a.writes>100&&b.reads>100,"fragmentation really exercised");
                }
                check(!c.isOpen()&&!d.isOpen(),"sockets closed");
            }
        }finally{Arrays.fill(k,(byte)0);}
    }
    private static final class Clock{long now;}
    private static final class Script implements NexusTcpLink.Stream{
        byte[] input=new byte[0];int pos;boolean closed,blockWrite,eof;
        void feed(byte[] bytes){input=bytes;pos=0;}
        public int write(byte[] data,int offset,int length){return blockWrite?0:length;}
        public int read(byte[] data,int offset,int length){
            if(eof)return -1;
            int n=Math.min(length,input.length-pos);System.arraycopy(input,pos,data,offset,n);pos+=n;return n;
        }
        public void close(){closed=true;}
    }
    private static byte[] record(NexusPacketCipher codec,int kind,byte[] payload)throws Exception{
        byte[] wire=codec.seal(kind,payload);
        return ByteBuffer.allocate(wire.length+2).putShort((short)wire.length).put(wire).array();
    }
    private static void fail(NexusTcpLink link,Script stream,String why)throws Exception{
        try{for(int i=0;i<6;i++)link.poll();throw new AssertionError("accepted "+why);}
        catch(IOException expected){check(stream.closed,"closed on "+why);}
    }
    private static void invalid()throws Exception{
        for(String scenario:new String[]{"oversize","short","EOF","partial timeout","blocked write","lease","bad proof","tag","replay","gap","unexpected control"}){
            byte[] k=key();var ctx=context();var s=new Script();var clock=new Clock();
            byte[] gtx=NexusHandshake.derive(k,ctx,NexusHandshake.Purpose.GUEST_TX);
            byte[] htx=NexusHandshake.derive(k,ctx,NexusHandshake.Purpose.HOST_TX);
            byte[] gp=NexusHandshake.derive(k,ctx,NexusHandshake.Purpose.GUEST_PROOF);
            try(var peer=new NexusPacketCipher(gtx,htx);
                var link=NexusTcpLink.open(s,k.clone(),ctx,NexusHandshake.Role.HOST,8_000*MS,()->clock.now)){
                switch(scenario){
                    case "oversize":s.feed(new byte[]{127,127});break;
                    case "short":s.feed(new byte[]{0,27});break;
                    case "EOF":s.eof=true;break;
                    case "partial timeout":s.feed(new byte[]{0});link.poll();clock.now=2_001*MS;break;
                    case "blocked write":s.blockWrite=true;link.poll();clock.now=2_001*MS;break;
                    case "lease":clock.now=8_000*MS;break;
                    case "bad proof":s.feed(record(peer,NexusPacketCipher.CONTROL,new byte[]{0}));break;
                    default:
                        s.feed(record(peer,NexusPacketCipher.CONTROL,NexusHandshake.makeProof(gp,ctx,NexusHandshake.Role.GUEST).getBytes(java.nio.charset.StandardCharsets.US_ASCII)));
                        link.poll();link.poll();check(link.isReady(),"script authenticated");
                        if(scenario.equals("unexpected control"))s.feed(record(peer,NexusPacketCipher.CONTROL,new byte[]{1}));
                        else if(scenario.equals("gap")){
                            record(peer,1,new byte[]{3});s.feed(record(peer,1,new byte[]{4}));
                        }else{
                            byte[] packet=record(peer,1,new byte[]{5});
                            if(scenario.equals("tag"))packet[packet.length-1]^=1;
                            else{s.feed(packet);link.poll();check(link.poll()!=null,"first record delivered");}
                            s.feed(packet);
                        }
                }
                fail(link,s,scenario);
            }finally{for(byte[] b:new byte[][]{k,gtx,htx,gp})Arrays.fill(b,(byte)0);}
        }
    }
    public static void main(String[] args)throws Exception{
        realTcp();invalid();
        System.out.println("Nexus TCP: real bidirectional framed AEAD, partial read/write and would-block, backpressure, malformed/tag/replay/gap/EOF/timeout/lease rejection passed");
    }
}

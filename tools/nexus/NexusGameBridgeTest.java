package com.dsrnative.app;

import java.io.IOException;
import java.net.InetAddress;
import java.net.InetSocketAddress;
import java.nio.ByteBuffer;
import java.nio.channels.ServerSocketChannel;
import java.nio.channels.SocketChannel;
import java.security.SecureRandom;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.concurrent.Executors;
import java.util.concurrent.TimeUnit;

public final class NexusGameBridgeTest {
    private static final long MS=1_000_000L;
    private static void check(boolean ok,String why){if(!ok)throw new AssertionError(why);}
    private static byte[] key(){byte[] k=new byte[32];new SecureRandom().nextBytes(k);return k;}
    private static NexusHandshake.Context ctx(String link,String hn,String gn){
        return new NexusHandshake.Context("test-room",link,"host","guest",hn,gn);
    }
    private static void wire()throws Exception{
        check(Arrays.equals(AdaptiveFrameWire.control(AdaptiveFrameWire.ACK,0x01020304),
                new byte[]{0,(byte)0xd7,1,0,1,2,3,4}),"legacy control golden bytes");
        check(Arrays.equals(AdaptiveFrameWire.data(new byte[]{0x42},false,2,7),
                new byte[]{1,(byte)0xd7,0,2,0,0,0,7,0x42}),"legacy data golden bytes");
        for(byte[] frame:NexusGameDiagnostic.frames(true))check(AdaptiveFrameWire.valid(frame),"valid fixture");
        check(NexusGameDiagnostic.frames(true)[0].length==8200,"exact existing max");
        for(byte[] invalid:new byte[][]{new byte[0],new byte[8201],new byte[8],
                AdaptiveFrameWire.data(new byte[0],false,0,1),AdaptiveFrameWire.data(new byte[]{1},true,2,1),
                AdaptiveFrameWire.control(4,1),AdaptiveFrameWire.control(1,0)})check(!AdaptiveFrameWire.valid(invalid),"invalid envelope");
        byte[] k=key();String hn=NexusHandshake.newNonce(),gn=NexusHandshake.newNonce(),link=NexusTcpLink.boundLink(NexusHandshake.newNonce());
        byte[] raw=NexusHandshake.derive(k,ctx(link,hn,gn),NexusHandshake.Purpose.HOST_TX),
                bridge=NexusHandshake.derive(k,ctx(NexusGameBridge.boundLink(link),hn,gn),NexusHandshake.Purpose.HOST_TX);
        try{check(!Arrays.equals(raw,bridge),"bridge key domain distinct");}
        finally{for(byte[] x:new byte[][]{k,raw,bridge})Arrays.fill(x,(byte)0);}
    }
    private static final class Socket implements NexusTcpLink.Stream{
        final SocketChannel c;int writes,reads;
        Socket(SocketChannel c)throws Exception{this.c=c;c.configureBlocking(false);}
        public int write(byte[] data,int off,int len)throws IOException{
            if(++writes%9==0)return 0;
            return c.write(ByteBuffer.wrap(data,off,Math.min(len,151)));
        }
        public int read(byte[] data,int off,int len)throws IOException{
            if(++reads%7==0)return 0;
            return c.read(ByteBuffer.wrap(data,off,Math.min(len,113)));
        }
        public void close(){try{c.close();}catch(IOException e){throw new AssertionError(e);}}
    }
    private static void realTcp()throws Exception{
        byte[] hk=null,gk=null;var context=ctx(NexusGameBridge.boundLink(NexusTcpLink.boundLink(NexusHandshake.newNonce())),
                NexusHandshake.newNonce(),NexusHandshake.newNonce());
        var workers=Executors.newFixedThreadPool(2);
        try(var listener=ServerSocketChannel.open();var hx=new NexusPeerExchange();var gx=new NexusPeerExchange()){
            hk=hx.derive(gx.publicKey());gk=gx.derive(hx.publicKey());
            check(Arrays.equals(hk,gk),"X25519 agreement");
            listener.bind(new InetSocketAddress(InetAddress.getLoopbackAddress(),0));
            try(var channelA=SocketChannel.open(listener.getLocalAddress());var channelB=listener.accept()){
                Socket a=new Socket(channelA),b=new Socket(channelB);long deadline=System.nanoTime()+8_000_000_000L;
                try(var hostLink=NexusTcpLink.open(a,hk,context,NexusHandshake.Role.HOST,deadline);
                    var guestLink=NexusTcpLink.open(b,gk,context,NexusHandshake.Role.GUEST,deadline);
                    var host=NexusGameBridge.open(hostLink);var guest=NexusGameBridge.open(guestLink)){
                    check(!host.offer(NexusGameDiagnostic.frames(true)[0]),"no frame before mutual proof");
                    var fa=workers.submit(()->{NexusGameDiagnostic.run(host,true,deadline,()->true);return null;});
                    var fb=workers.submit(()->{NexusGameDiagnostic.run(guest,false,deadline,()->true);return null;});
                    fa.get(8,TimeUnit.SECONDS);fb.get(8,TimeUnit.SECONDS);
                    check(a.writes>70&&b.reads>70,"real fragmented TCP operations");
                }
            }
        }finally{workers.shutdownNow();if(hk!=null)Arrays.fill(hk,(byte)0);if(gk!=null)Arrays.fill(gk,(byte)0);}
    }
    private static final class Clock{long now;}
    /** Produces only packets authenticated by the real AEAD, including malicious peer metadata. */
    private static final class Harness implements NexusGameBridge.Transport{
        final List<byte[]> sent=new ArrayList<>();
        final ArrayDeque<NexusPacketCipher.Packet> incoming=new ArrayDeque<>();
        final NexusPacketCipher sender,receiver;
        boolean closed,blocked,ready=true;
        Harness(){
            byte[] a=key(),b=key();
            try{sender=new NexusPacketCipher(a,b);receiver=new NexusPacketCipher(b,a);}
            finally{Arrays.fill(a,(byte)0);Arrays.fill(b,(byte)0);}
        }
        public boolean ready(){return ready&&!closed;}
        public boolean idle(){return !closed;}
        public boolean send(byte[] data){if(blocked)return false;sent.add(data.clone());return true;}
        public NexusPacketCipher.Packet poll(){return incoming.poll();}
        void feed(int kind,byte[] data)throws Exception{var p=receiver.open(sender.seal(kind,data));check(p!=null,"fixture authenticated");incoming.add(p);}
        public void close(){closed=true;sender.close();receiver.close();for(var p:incoming)Arrays.fill(p.payload,(byte)0);incoming.clear();}
    }
    private static List<byte[]> pieces()throws Exception{
        Harness h=new Harness();Clock c=new Clock();byte[] max=NexusGameDiagnostic.frames(true)[0],copy=max.clone();
        try(var bridge=new NexusGameBridge(h,()->c.now)){
            check(bridge.offer(max),"accepted maximum");max[0]=99; // queued copy must not alias caller
            check(!bridge.offer(copy),"only one message in flight");
            h.blocked=true;bridge.poll();check(h.sent.isEmpty(),"blocked send did not advance");
            h.blocked=false;for(int i=0;i<16&&!bridge.idle();i++)bridge.poll();
            check(bridge.idle()&&h.sent.size()==8,"eight bounded fragments");
            check(h.sent.stream().allMatch(p->p.length<=NexusPacketCipher.MAX_PAYLOAD),"MTU payload cap");
            return new ArrayList<>(h.sent);
        }
    }
    private static void reassembly()throws Exception{
        List<byte[]> pieces=pieces();Clock c=new Clock();Harness h=new Harness();
        try(var bridge=new NexusGameBridge(h,()->c.now)){
            for(int i=0;i<pieces.size();i++){
                h.feed(NexusPacketCipher.GAMEPLAY,pieces.get(i));byte[] frame=bridge.poll();
                if(i==pieces.size()-1)check(Arrays.equals(frame,NexusGameDiagnostic.frames(true)[0]),"byte-exact max frame");
                else check(frame==null,"no partial delivery");
            }
            h.feed(NexusPacketCipher.GAMEPLAY,pieces.get(0));
            try{bridge.poll();throw new AssertionError("replayed logical id");}catch(IOException e){check(h.closed,"replay closed");}
        }
        for(String bad:new String[]{"magic","version","id","total","count","index","truncated","kind","repeat","changed size","timeout","bad D7","blocked sender"}){
            Clock clock=new Clock();Harness io=new Harness();
            try(var bridge=new NexusGameBridge(io,()->clock.now)){
                byte[] piece=pieces.get(0).clone();int kind=NexusPacketCipher.GAMEPLAY;
                switch(bad){
                    case "magic":piece[0]=0;break;
                    case "version":piece[1]=2;break;
                    case "id":piece[5]=2;break;
                    case "total":piece[6]=(byte)0xff;break;
                    case "count":piece[9]=9;break;
                    case "index":piece[8]=1;break;
                    case "truncated":piece=Arrays.copyOf(piece,piece.length-1);break;
                    case "kind":kind=NexusPacketCipher.TEXT;break;
                    case "repeat":io.feed(kind,piece);bridge.poll();break;
                    case "changed size":
                        io.feed(kind,piece);bridge.poll();piece=pieces.get(1).clone();
                        ByteBuffer.wrap(piece).putShort(6,(short)8199);break;
                    case "timeout":io.feed(kind,piece);bridge.poll();clock.now=2000*MS;break;
                    case "bad D7":
                        piece[10]=3;
                        io.feed(kind,piece);bridge.poll();
                        for(int i=1;i<pieces.size()-1;i++){io.feed(kind,pieces.get(i));bridge.poll();}
                        piece=pieces.get(pieces.size()-1).clone();break;
                    case "blocked sender":io.blocked=true;bridge.offer(NexusGameDiagnostic.frames(true)[0]);clock.now=2000*MS;break;
                }
                if(!bad.equals("timeout")&&!bad.equals("blocked sender"))io.feed(kind,piece);
                try{bridge.poll();throw new AssertionError("accepted "+bad);}catch(IOException e){check(io.closed,"closed on "+bad);}
            }
        }
    }
    public static void main(String[] args)throws Exception{
        wire();reassembly();realTcp();
        System.out.println("Nexus game-frame bridge: legacy D7 golden vectors, separate key domain, real bidirectional authenticated TCP (8200-byte max, exact 5 frames each way), bounded queue, partial I/O, malformed/replayed/gap/changed/timeout rejection passed");
    }
}

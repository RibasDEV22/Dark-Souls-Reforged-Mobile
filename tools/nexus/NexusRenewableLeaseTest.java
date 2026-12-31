package com.dsrnative.app;

import java.io.IOException;
import java.net.InetAddress;
import java.net.InetSocketAddress;
import java.nio.ByteBuffer;
import java.nio.channels.ServerSocketChannel;
import java.nio.channels.SocketChannel;
import java.util.Arrays;
import java.util.UUID;

public final class NexusRenewableLeaseTest {
    private static final long MS=1_000_000L;
    private static final class Clock{long now;}
    private static void check(boolean b,String why){if(!b)throw new AssertionError(why);}
    private static NexusRenewableLease lease(Clock c,String id,String generation)throws Exception{
        return new NexusRenewableLease(id,generation,c.now,8000,60000,()->c.now);
    }
    private static void confirm(NexusRenewableLease a)throws Exception{
        String nonce=NexusHandshake.newNonce();int next=a.request(nonce);
        a.accept(a.id(),a.generation(),next,nonce,8000);
    }
    private static void invalid()throws Exception{
        for(String scenario:new String[]{"id","generation","nonce","seq","ttl","old deadline","replay","revoked","unsolicited","no extension"}){
            Clock c=new Clock();var l=lease(c,NexusHandshake.newNonce(),UUID.randomUUID().toString());
            c.now=3500*MS;check(l.beginRefresh(),"refresh window");check(!l.beginRefresh(),"one pending");
            String nonce=NexusHandshake.newNonce();int seq=scenario.equals("unsolicited")?1:l.request(nonce);
            String id=l.id(),gen=l.generation();long ttl=8000;
            switch(scenario){
                case "id":id=NexusHandshake.newNonce();break;
                case "generation":gen=UUID.randomUUID().toString();break;
                case "nonce":nonce=NexusHandshake.newNonce();break;
                case "seq":seq=2;break;
                case "ttl":ttl=8001;break;
                case "old deadline":c.now=8000*MS;break;
                case "replay":l.accept(id,gen,seq,nonce,ttl);break;
                case "revoked":l.revoke();break;
                case "no extension":ttl=1500;break;
            }
            try{l.accept(id,gen,seq,nonce,ttl);throw new AssertionError("accepted "+scenario);}
            catch(IOException e){try{l.check();throw new AssertionError("did not revoke "+scenario);}catch(IOException expected){}}
        }
        Clock c=new Clock();var l=lease(c,NexusHandshake.newNonce(),UUID.randomUUID().toString());
        check(!l.beginRefresh(),"no early renewal");long hard=l.hardDeadline();
        for(int i=0;i<32;i++){
            c.now+=3500*MS;
            try{if(l.beginRefresh())confirm(l);else if(c.now>=l.deadline())break;}
            catch(IOException e){break;}
            check(l.deadline()<=hard,"absolute key expiry");
        }
        c.now=hard;try{l.check();throw new AssertionError("hard expiry");}catch(IOException expected){}
        c=new Clock();var delayed=lease(c,NexusHandshake.newNonce(),UUID.randomUUID().toString());
        c.now=3500*MS;check(delayed.beginRefresh(),"refresh");String nonce=NexusHandshake.newNonce();
        delayed.request(nonce);c.now=4500*MS;delayed.accept(delayed.id(),delayed.generation(),1,nonce,8000);
        check(delayed.deadline()==11500*MS,"deadline anchored to request not response");
    }
    private static final class Socket implements NexusTcpLink.Stream{
        final SocketChannel c;
        Socket(SocketChannel c)throws Exception{this.c=c;c.configureBlocking(false);}
        public int write(byte[] b,int o,int n)throws IOException{return c.write(ByteBuffer.wrap(b,o,Math.min(n,151)));}
        public int read(byte[] b,int o,int n)throws IOException{return c.read(ByteBuffer.wrap(b,o,Math.min(n,113)));}
        public void close(){try{c.close();}catch(IOException e){throw new AssertionError(e);}}
    }
    private static void actualSocket()throws Exception{
        Clock clock=new Clock();String id=NexusHandshake.newNonce(),generation=UUID.randomUUID().toString();
        var a=lease(clock,id,generation);var b=lease(clock,id,generation);
        String bound=NexusRenewableLease.boundLink(NexusGameBridge.boundLink(NexusTcpLink.boundLink(id)));
        var ctx=new NexusHandshake.Context("room",bound,"host","guest",NexusHandshake.newNonce(),NexusHandshake.newNonce());
        try(var hx=new NexusPeerExchange();var gx=new NexusPeerExchange();var listener=ServerSocketChannel.open()){
            byte[] hk=hx.derive(gx.publicKey()),gk=gx.derive(hx.publicKey());
            try{
                listener.bind(new InetSocketAddress(InetAddress.getLoopbackAddress(),0));
                try(var h=SocketChannel.open(listener.getLocalAddress());var g=listener.accept();
                    var hl=NexusTcpLink.openRenewable(new Socket(h),hk,ctx,NexusHandshake.Role.HOST,a);
                    var gl=NexusTcpLink.openRenewable(new Socket(g),gk,ctx,NexusHandshake.Role.GUEST,b);
                    var hb=NexusGameBridge.open(hl);var gb=NexusGameBridge.open(gl)){
                    int hs=0,gs=0,hr=0,gr=0;byte[][] host=new byte[20][],guest=new byte[20][];
                    for(int k=0;k<4;k++){
                        System.arraycopy(NexusGameDiagnostic.frames(true,k),0,host,k*5,5);
                        System.arraycopy(NexusGameDiagnostic.frames(false,k),0,guest,k*5,5);
                    }
                    while(clock.now<25000*MS){
                        // Explicit, simulated WSS confirmations; network/server
                        // authorization itself is covered by Server WS tests.
                        if(a.sequence()<3&&a.beginRefresh())confirm(a);
                        if(b.sequence()<3&&b.beginRefresh())confirm(b);
                        var x=hb.poll();var y=gb.poll();
                        if(x!=null){check(hr<20&&Arrays.equals(x,guest[hr]),"host payload");hr++;}
                        if(y!=null){check(gr<20&&Arrays.equals(y,host[gr]),"guest payload");gr++;}
                        if(hs<20&&hs/5<=a.sequence()&&hb.ready()&&hb.offer(host[hs]))hs++;
                        if(gs<20&&gs/5<=b.sequence()&&gb.ready()&&gb.offer(guest[gs]))gs++;
                        if(hs==20&&gs==20&&hr==20&&gr==20&&hb.idle()&&gb.idle())break;
                        clock.now+=5*MS;Thread.sleep(1);
                    }
                    check(hr==20&&gr==20&&a.sequence()==3&&b.sequence()==3&&clock.now>8000*MS,
                            "same TCP streams carried data after original lease across 3 renewals");
                    a.revoke();
                    try{hb.poll();throw new AssertionError("revoked stream still active");}catch(IOException expected){check(!h.isOpen(),"revocation closed TCP");}
                }
            }finally{Arrays.fill(hk,(byte)0);Arrays.fill(gk,(byte)0);}
        }
    }
    public static void main(String[] args)throws Exception{
        invalid();actualSocket();
        System.out.println("Nexus renewable lease: bound nonce/sequence/generation, conservative deadline, no resurrection, hard key expiry, actual TCP D7 exchange across 3 simulated renewals and revocation passed");
    }
}

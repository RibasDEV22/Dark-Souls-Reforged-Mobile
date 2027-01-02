package com.dsrnative.app;

import java.security.GeneralSecurityException;
import java.util.Arrays;
import java.util.Base64;

public final class NexusPeerExchangeTest {
    private static void check(boolean ok,String label){if(!ok)throw new AssertionError(label);}
    public static void main(String[] args)throws Exception{
        if(args.length==3&&"--interop".equals(args[0])){
            // Only test process exchanges generated public material/proof;
            // no private key or raw shared secret is printed.
            try(var exchange=new NexusPeerExchange()){
                byte[] secret=exchange.derive(args[1]);
                byte[] proofKey=null;
                try{
                    var context=new NexusHandshake.Context("interop-room","interop-link","host","guest",args[2],args[2]);
                    proofKey=NexusHandshake.derive(secret,context,NexusHandshake.Purpose.GUEST_PROOF);
                    System.out.println(exchange.publicKey()+" "+NexusHandshake.makeProof(proofKey,context,NexusHandshake.Role.GUEST));
                }finally{
                    Arrays.fill(secret,(byte)0);
                    if(proofKey!=null)Arrays.fill(proofKey,(byte)0);
                }
            }
            return;
        }
        try(var x=new NexusPeerExchange();var y=new NexusPeerExchange();
            var a=new NexusDatagramLinkTest.Udp();var b=new NexusDatagramLinkTest.Udp()){
            a.connect(b);b.connect(a);
            byte[] hx=x.derive(y.publicKey()),gx=y.derive(x.publicKey());
            check(Arrays.equals(hx,gx),"shared secret");
            try{x.derive(y.publicKey());throw new AssertionError("reused key");}
            catch(GeneralSecurityException expected){}
            var context=new NexusHandshake.Context("diagnostic-room",NexusHandshake.newNonce(),"host","guest",NexusHandshake.newNonce(),NexusHandshake.newNonce());
            try(var host=NexusDatagramLink.open(a,hx,context,NexusHandshake.Role.HOST);
                var guest=NexusDatagramLink.open(b,gx,context,NexusHandshake.Role.GUEST)){
                long end=System.nanoTime()+2_000_000_000L;
                while((!host.isReady()||!guest.isReady())&&System.nanoTime()<end){host.poll();guest.poll();Thread.sleep(2);}
                check(host.isReady()&&guest.isReady(),"peer proof");
                for(int kind=1;kind<=3;kind++){
                    check(host.send(kind,new byte[]{(byte)kind}),"host send");
                    check(NexusDatagramLinkTest.await(guest).kind==kind,"guest recv");
                    check(guest.send(kind,new byte[]{(byte)kind}),"guest send");
                    check(NexusDatagramLinkTest.await(host).kind==kind,"host recv");
                }
                check(Arrays.equals(hx,new byte[32])&&Arrays.equals(gx,new byte[32]),"shared secret wiped");
            }
        }
        for(String bad:new String[]{"bad",Base64.getUrlEncoder().withoutPadding().encodeToString(new byte[32])}){
            try(var peer=new NexusPeerExchange()){
                try{peer.derive(bad);throw new AssertionError("invalid peer key accepted");}
                catch(GeneralSecurityException expected){}
            }
        }
        try(var peer=new NexusPeerExchange()){
            try{peer.derive(peer.publicKey());throw new AssertionError("self key accepted");}
            catch(GeneralSecurityException expected){}
        }
        System.out.println("Platform X25519 -> real UDP mutual proof, three bidirectional frame types, invalid/reused key rejection passed");
    }
}

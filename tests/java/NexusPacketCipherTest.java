package com.dsrnative.app;

import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.util.Arrays;

public final class NexusPacketCipherTest {
    private static void check(boolean v) {
        if (!v) throw new AssertionError("Nexus packet regression");
    }
    private static byte[] hex(String s) {
        byte[] b = new byte[s.length()/2];
        for (int i=0; i<b.length; i++) b[i]=(byte)Integer.parseInt(s.substring(i*2,i*2+2),16);
        return b;
    }
    private static void rejected(Runnable r) {
        try { r.run(); } catch (IllegalArgumentException | IllegalStateException e) { return; }
        throw new AssertionError("invalid state accepted");
    }
    public static void main(String[] args) throws Exception {
        byte[] a = new byte[32], b = new byte[32];
        for (int i=0;i<32;i++) { a[i]=(byte)i; b[i]=(byte)(i+32); }
        rejected(() -> new NexusPacketCipher(a,a));
        try (NexusPacketCipher host = new NexusPacketCipher(a,b);
             NexusPacketCipher guest = new NexusPacketCipher(b,a)) {
            byte[] abc = "abc".getBytes(StandardCharsets.US_ASCII);
            byte[] first = host.seal(NexusPacketCipher.GAMEPLAY,abc);
            check(Arrays.equals(first,hex("0101000000000000000000036fded6206f0165ff5e21de3f2512fd909e6f45")));
            check(host.open(first)==null);
            byte[] bad = first.clone();
            bad[1]=2;
            check(guest.open(bad)==null);
            bad=first.clone(); bad[bad.length-1]^=1;
            check(guest.open(bad)==null);
            bad=first.clone(); ByteBuffer.wrap(bad).putLong(2,100000);
            check(guest.open(bad)==null);
            bad=first.clone(); bad[11]=4;
            check(guest.open(bad)==null);
            check(guest.open(Arrays.copyOf(first,first.length-1))==null);
            NexusPacketCipher.Packet p = guest.open(first);
            check(p!=null && p.kind==1 && p.sequence==0 && Arrays.equals(p.payload,abc));
            check(guest.open(first)==null);
            byte[] one=host.seal(2,new byte[0]);
            byte[] two=host.seal(3,new byte[]{42});
            check(guest.open(two).sequence==2);
            check(guest.open(one).payload.length==0);
            check(guest.open(one)==null);
            byte[] old=host.seal(4,new byte[]{1});
            byte[] latest=null;
            for(int i=0;i<64;i++) latest=host.seal(1,new byte[]{2});
            check(guest.open(latest).sequence==67);
            check(guest.open(old)==null);
            byte[] reply=guest.seal(4,new byte[NexusPacketCipher.MAX_PAYLOAD]);
            check(reply.length==NexusPacketCipher.MAX_PACKET);
            check(host.open(reply).payload.length==NexusPacketCipher.MAX_PAYLOAD);
            check(guest.open(new byte[NexusPacketCipher.MAX_PACKET+1])==null);
            try { host.seal(1,new byte[NexusPacketCipher.MAX_PAYLOAD+1]); throw new AssertionError(); }
            catch(IllegalArgumentException expected) {}
            try { host.seal(0,new byte[0]); throw new AssertionError(); }
            catch(IllegalArgumentException expected) {}
            // Exercise nonce exhaustion without encrypting a million packets in CI.
            java.lang.reflect.Field seq=NexusPacketCipher.class.getDeclaredField("nextTx");
            seq.setAccessible(true);
            seq.setLong(host,NexusPacketCipher.PACKET_LIMIT-1);
            check(guest.open(host.seal(1,abc)).sequence==NexusPacketCipher.PACKET_LIMIT-1);
            try { host.seal(1,abc); throw new AssertionError(); }
            catch(IllegalStateException expected) {}
            host.close();
            try { host.open(reply); throw new AssertionError(); }
            catch(IllegalStateException expected) {}
        }
        System.out.println("Nexus packet AEAD/replay regressions passed");
    }
}

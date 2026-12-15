package com.dsrnative.app;

import java.net.*;
import java.nio.ByteBuffer;
import java.nio.channels.DatagramChannel;
import java.security.SecureRandom;
import java.util.Arrays;
import java.util.Base64;

/** Real localhost UDP, using exactly the link/codec classes built for Android. No libzt/runtime claims. */
public final class NexusDatagramLinkTest {
    private static void check(boolean value, String message) {
        if (!value) throw new AssertionError(message);
    }
    private static final class Udp implements NexusDatagramLink.Datagram {
        final DatagramChannel channel = DatagramChannel.open();
        byte[] last;
        Udp() throws Exception {
            channel.bind(new InetSocketAddress(InetAddress.getLoopbackAddress(),0));
            channel.configureBlocking(false);
        }
        void connect(Udp other) throws Exception { channel.connect(other.channel.getLocalAddress()); }
        public int send(byte[] packet) throws java.io.IOException {
            last = packet.clone();
            return channel.write(ByteBuffer.wrap(packet));
        }
        public int receive(byte[] buffer) throws java.io.IOException { return channel.read(ByteBuffer.wrap(buffer)); }
        public void close() { try { channel.close(); } catch (java.io.IOException e) { throw new AssertionError(e); } }
    }
    private static NexusPacketCipher.Packet await(NexusDatagramLink link) throws Exception {
        long deadline = System.nanoTime() + 2_000_000_000L;
        while (System.nanoTime() < deadline) {
            NexusPacketCipher.Packet packet = link.poll();
            if (packet != null) return packet;
            Thread.sleep(2);
        }
        throw new AssertionError("UDP delivery timeout");
    }
    private static byte[] fresh() {
        byte[] key = new byte[32]; new SecureRandom().nextBytes(key); return key;
    }
    public static void main(String[] args) throws Exception {
        byte[] key = fresh();
        String nonce1 = Base64.getUrlEncoder().withoutPadding().encodeToString(fresh());
        String nonce2 = Base64.getUrlEncoder().withoutPadding().encodeToString(fresh());
        var context = new NexusHandshake.Context("room", "link", "host", "guest", nonce1, nonce2);
        try (Udp a = new Udp(); Udp b = new Udp()) {
            a.connect(b); b.connect(a);
            byte[] hostKey = key.clone(), guestKey = key.clone();
            try (var host = NexusDatagramLink.open(a,hostKey,context,NexusHandshake.Role.HOST);
                 var guest = NexusDatagramLink.open(b,guestKey,context,NexusHandshake.Role.GUEST)) {
                check(Arrays.equals(hostKey,new byte[32]) && Arrays.equals(guestKey,new byte[32]),"grant wiped");
                check(!host.send(1,new byte[] {1}),"pre-auth send rejected");
                long deadline = System.nanoTime() + 2_000_000_000L;
                while ((!host.isReady() || !guest.isReady()) && System.nanoTime() < deadline) {
                    host.poll(); guest.poll(); Thread.sleep(2);
                }
                check(host.isReady() && guest.isReady(),"mutual proof");
                for (int kind=1; kind<=3; kind++) {
                    byte[] data = new byte[NexusPacketCipher.MAX_PAYLOAD]; Arrays.fill(data,(byte)kind);
                    check(host.send(kind,data),"host send");
                    var received = await(guest);
                    check(received.kind==kind && Arrays.equals(received.payload,data),"guest payload");
                    check(guest.send(kind,data),"guest send");
                    received = await(host);
                    check(received.kind==kind && Arrays.equals(received.payload,data),"host payload");
                }
                byte[] replay = a.last.clone();
                a.channel.write(ByteBuffer.wrap(replay));
                byte[] tampered = replay.clone(); tampered[10]^=1;
                a.channel.write(ByteBuffer.wrap(tampered));
                a.channel.write(ByteBuffer.wrap(new byte[1181]));
                for (int i=0;i<20;i++) { check(guest.poll()==null,"replay/invalid/oversize rejected"); Thread.sleep(2); }
                int blocked=0;
                for (int i=0;i<100;i++) if (!host.send(1,new byte[]{1})) blocked++;
                check(blocked>0,"pacing bounds bursts");
            }
            check(!a.channel.isOpen() && !b.channel.isOpen(),"sockets closed");
        }
        try (Udp a = new Udp(); Udp b = new Udp()) {
            a.connect(b); b.connect(a);
            try (var host = NexusDatagramLink.open(a,fresh(),context,NexusHandshake.Role.HOST);
                 var guest = NexusDatagramLink.open(b,fresh(),context,NexusHandshake.Role.GUEST)) {
                long deadline=System.nanoTime()+600_000_000L;
                while (System.nanoTime()<deadline) { host.poll(); guest.poll(); Thread.sleep(2); }
                check(!host.isReady() && !guest.isReady(),"wrong grant cannot authenticate");
            }
        }
        Arrays.fill(key,(byte)0);
        System.out.println("Nexus real UDP loopback: mutual proof, 3 bidirectional packet kinds, invalid/replayed/oversized frames, pacing, wrong grant and cleanup passed");
    }
}

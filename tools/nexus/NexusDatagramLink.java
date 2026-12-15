package com.dsrnative.app;

import com.dsrnative.nexus.NativeNode;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.security.GeneralSecurityException;
import java.util.Arrays;

/**
 * Experimental worker-owned authenticated datagram link. The caller must deliver
 * a fresh, one-use grant over a trusted channel and independently verify the
 * controller membership and endpoint. This is not ZeroTier identity proof.
 */
final class NexusDatagramLink implements AutoCloseable {
    interface Datagram extends AutoCloseable {
        int send(byte[] packet) throws IOException;
        int receive(byte[] buffer) throws IOException;
        void close();
    }
    static Datagram openNative(byte[] peer, int localPort, int remotePort) throws IOException {
        long handle = NativeNode.openUdp(peer, localPort, remotePort);
        if (handle <= 0) throw new IOException("Nexus UDP unavailable");
        return new Datagram() {
            public int send(byte[] packet) { return NativeNode.sendUdp(handle, packet); }
            public int receive(byte[] buffer) { return NativeNode.receiveUdp(handle, buffer); }
            public void close() { NativeNode.closeUdp(handle); }
        };
    }

    private static final long HANDSHAKE_NS = 15_000_000_000L, RETRY_NS = 250_000_000L;
    private static final long LINK_NS = 300_000_000_000L;
    private static final double RATE = 60, BURST = 8;
    private final Datagram socket;
    private final NexusPacketCipher cipher;
    private final byte[] ownProof, peerProof, receiveBuffer = new byte[NexusPacketCipher.MAX_PACKET + 1];
    private final long started;
    private long lastRefill, nextProof;
    private double tokens = BURST;
    private boolean ready, closed;

    /** Consumes and erases the supplied grant secret, including on failure. Never reuse it. */
    static NexusDatagramLink open(Datagram socket, byte[] oneUseKey, NexusHandshake.Context context,
                                  NexusHandshake.Role role) throws GeneralSecurityException {
        byte[] tx = null, rx = null, hp = null, gp = null;
        try {
            if (socket == null || role == null) throw new IllegalArgumentException("invalid link");
            tx = NexusHandshake.derive(oneUseKey, context, role == NexusHandshake.Role.HOST
                    ? NexusHandshake.Purpose.HOST_TX : NexusHandshake.Purpose.GUEST_TX);
            rx = NexusHandshake.derive(oneUseKey, context, role == NexusHandshake.Role.HOST
                    ? NexusHandshake.Purpose.GUEST_TX : NexusHandshake.Purpose.HOST_TX);
            hp = NexusHandshake.derive(oneUseKey, context, NexusHandshake.Purpose.HOST_PROOF);
            gp = NexusHandshake.derive(oneUseKey, context, NexusHandshake.Purpose.GUEST_PROOF);
            byte[] host = NexusHandshake.makeProof(hp, context, NexusHandshake.Role.HOST)
                    .getBytes(StandardCharsets.US_ASCII);
            byte[] guest = NexusHandshake.makeProof(gp, context, NexusHandshake.Role.GUEST)
                    .getBytes(StandardCharsets.US_ASCII);
            return new NexusDatagramLink(socket, new NexusPacketCipher(tx, rx),
                    role == NexusHandshake.Role.HOST ? host : guest,
                    role == NexusHandshake.Role.HOST ? guest : host);
        } catch (GeneralSecurityException | RuntimeException e) {
            if (socket != null) socket.close();
            throw e;
        } finally {
            for (byte[] key : new byte[][] {oneUseKey, tx, rx, hp, gp})
                if (key != null) Arrays.fill(key, (byte) 0);
        }
    }
    private NexusDatagramLink(Datagram socket, NexusPacketCipher cipher, byte[] ownProof, byte[] peerProof) {
        this.socket = socket; this.cipher = cipher; this.ownProof = ownProof; this.peerProof = peerProof;
        started = lastRefill = nextProof = System.nanoTime();
    }
    boolean isReady() { return ready && !closed; }

    private void check(long now) throws IOException {
        if (closed) throw new IOException("Nexus link closed");
        long age = now - started;
        if (age >= LINK_NS || (!ready && age >= HANDSHAKE_NS)) {
            close(); throw new IOException("Nexus link expired");
        }
    }
    private boolean sendPacket(int kind, byte[] payload, long now) throws IOException, GeneralSecurityException {
        tokens = Math.min(BURST, tokens + Math.max(0, now - lastRefill) * RATE / 1_000_000_000d);
        lastRefill = now;
        if (tokens < 1) return false; // no unbounded waiting/queue
        tokens--;
        byte[] wire = cipher.seal(kind, payload);
        int n = socket.send(wire);
        if (n == wire.length) return true;
        if (n == 0) return false; // never retransmit an AEAD nonce; next attempt seals anew
        throw new IOException("Nexus datagram send failed");
    }

    /** Worker ticks this even when idle. At most one read and one proof write per call. */
    NexusPacketCipher.Packet poll() throws IOException, GeneralSecurityException {
        long now = System.nanoTime();
        try {
            check(now);
            if (now - started < HANDSHAKE_NS && now - nextProof >= 0) {
                sendPacket(NexusPacketCipher.CONTROL, ownProof, now);
                nextProof = now + RETRY_NS;
            }
            int n = socket.receive(receiveBuffer);
            if (n < 0) throw new IOException("Nexus datagram receive failed");
            if (n < NexusPacketCipher.HEADER + NexusPacketCipher.TAG || n > NexusPacketCipher.MAX_PACKET)
                return null;
            NexusPacketCipher.Packet packet = cipher.open(Arrays.copyOf(receiveBuffer, n));
            if (packet == null) return null;
            if (packet.kind == NexusPacketCipher.CONTROL) {
                if (java.security.MessageDigest.isEqual(peerProof, packet.payload)) ready = true;
                Arrays.fill(packet.payload, (byte)0);
                return null;
            }
            return ready ? packet : null; // reject application data before peer proof
        } catch (IOException | GeneralSecurityException | RuntimeException e) {
            close(); throw e;
        }
    }

    boolean send(int kind, byte[] payload) throws IOException, GeneralSecurityException {
        if (kind < NexusPacketCipher.GAMEPLAY || kind > NexusPacketCipher.TEXT ||
                payload == null || payload.length > NexusPacketCipher.MAX_PAYLOAD)
            throw new IllegalArgumentException("invalid user datagram");
        long now = System.nanoTime();
        try {
            check(now);
            return ready && sendPacket(kind, payload, now);
        } catch (IOException | GeneralSecurityException | RuntimeException e) {
            close(); throw e;
        }
    }

    @Override public void close() {
        if (closed) return;
        closed = true; ready = false;
        try { socket.close(); } finally {
            cipher.close();
            Arrays.fill(ownProof, (byte)0);
            Arrays.fill(peerProof, (byte)0);
            Arrays.fill(receiveBuffer, (byte)0);
        }
    }
}

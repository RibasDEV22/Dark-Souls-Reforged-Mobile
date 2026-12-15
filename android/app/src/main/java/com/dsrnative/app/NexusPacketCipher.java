package com.dsrnative.app;

import java.nio.ByteBuffer;
import java.security.GeneralSecurityException;
import java.security.MessageDigest;
import java.util.Arrays;
import javax.crypto.Cipher;
import javax.crypto.spec.GCMParameterSpec;
import javax.crypto.spec.SecretKeySpec;

/**
 * Experimental per-link datagram codec, not wired to gameplay.
 * Exactly one instance per fresh directional key pair; never recreate with old keys.
 */
final class NexusPacketCipher implements AutoCloseable {
    static final int MAX_PAYLOAD = 1152;
    static final int HEADER = 12, TAG = 16, MAX_PACKET = HEADER + TAG + MAX_PAYLOAD;
    static final int GAMEPLAY = 1, VOICE = 2, TEXT = 3, CONTROL = 4;
    static final long PACKET_LIMIT = 1L << 20;
    private final byte[] txKey, rxKey;
    private long nextTx, highestRx = -1, rxBitmap;
    private boolean closed;

    NexusPacketCipher(byte[] txKey, byte[] rxKey) {
        if (txKey == null || rxKey == null || txKey.length != 32 || rxKey.length != 32
                || MessageDigest.isEqual(txKey, rxKey))
            throw new IllegalArgumentException("invalid directional keys");
        this.txKey = txKey.clone();
        this.rxKey = rxKey.clone();
    }

    static final class Packet {
        final int kind;
        final long sequence;
        final byte[] payload;
        private Packet(int kind, long sequence, byte[] payload) {
            this.kind = kind;
            this.sequence = sequence;
            this.payload = payload;
        }
    }

    private static boolean validKind(int kind) {
        return kind >= GAMEPLAY && kind <= CONTROL;
    }

    private static byte[] nonce(long seq) {
        return ByteBuffer.allocate(12).putInt(0).putLong(seq).array();
    }

    private static Cipher cipher(int mode, byte[] key, long seq, byte[] header)
            throws GeneralSecurityException {
        Cipher c = Cipher.getInstance("AES/GCM/NoPadding");
        c.init(mode, new SecretKeySpec(key, "AES"), new GCMParameterSpec(128, nonce(seq)));
        c.updateAAD(header);
        return c;
    }

    private void requireOpen() {
        if (closed) throw new IllegalStateException("packet cipher closed");
    }

    synchronized byte[] seal(int kind, byte[] payload) throws GeneralSecurityException {
        requireOpen();
        if (!validKind(kind) || payload == null || payload.length > MAX_PAYLOAD)
            throw new IllegalArgumentException("invalid packet");
        if (nextTx >= PACKET_LIMIT) throw new IllegalStateException("fresh session keys required");
        // Reserve before encryption: even a provider error cannot cause nonce reuse.
        long seq = nextTx++;
        byte[] header = ByteBuffer.allocate(HEADER).put((byte)1).put((byte)kind)
                .putLong(seq).putShort((short)payload.length).array();
        byte[] body = cipher(Cipher.ENCRYPT_MODE, txKey, seq, header).doFinal(payload);
        return ByteBuffer.allocate(header.length + body.length).put(header).put(body).array();
    }

    private boolean eligible(long seq) {
        if (seq < 0 || seq >= PACKET_LIMIT) return false;
        if (seq > highestRx) return true;
        long distance = highestRx - seq;
        return distance < 64 && (rxBitmap & (1L << (int)distance)) == 0;
    }

    private void accept(long seq) {
        if (seq > highestRx) {
            long delta = seq - highestRx;
            rxBitmap = delta >= 64 ? 1L : (rxBitmap << (int)delta) | 1L;
            highestRx = seq;
        } else {
            rxBitmap |= 1L << (int)(highestRx - seq);
        }
    }

    /** Returns null for malformed, unauthenticated or replayed packets. */
    synchronized Packet open(byte[] packet) throws GeneralSecurityException {
        requireOpen();
        if (packet == null || packet.length < HEADER + TAG || packet.length > MAX_PACKET) return null;
        // Own the bounded input while parsing/authenticating it.
        byte[] wire = packet.clone();
        ByteBuffer b = ByteBuffer.wrap(wire);
        int version = b.get() & 255, kind = b.get() & 255;
        long seq = b.getLong();
        int size = b.getShort() & 65535;
        if (version != 1 || !validKind(kind) || size > MAX_PAYLOAD
                || wire.length != HEADER + TAG + size || !eligible(seq)) return null;
        byte[] header = Arrays.copyOf(wire, HEADER);
        byte[] plain;
        try {
            plain = cipher(Cipher.DECRYPT_MODE, rxKey, seq, header)
                    .doFinal(wire, HEADER, wire.length - HEADER);
        } catch (javax.crypto.BadPaddingException e) {
            return null;
        }
        // Never advance the replay window based on unauthenticated headers.
        accept(seq);
        return new Packet(kind, seq, plain);
    }

    @Override public synchronized void close() {
        if (closed) return;
        closed = true;
        Arrays.fill(txKey, (byte)0);
        Arrays.fill(rxKey, (byte)0);
        rxBitmap = 0;
    }
}

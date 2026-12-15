package com.dsrnative.app;

import java.io.ByteArrayOutputStream;
import java.nio.charset.StandardCharsets;
import java.security.GeneralSecurityException;
import java.security.MessageDigest;
import java.security.SecureRandom;
import java.util.Arrays;
import java.util.Base64;
import javax.crypto.Mac;
import javax.crypto.spec.SecretKeySpec;

/** Experimental Nexus v1 wire reference. No live transport or lobby integration. */
final class NexusHandshake {
    private static final byte[] DOMAIN = ascii("DSRM-NEXUS-HANDSHAKE-v1\0");
    private static final Base64.Encoder ENCODER = Base64.getUrlEncoder().withoutPadding();
    private static final Base64.Decoder DECODER = Base64.getUrlDecoder();
    private static final SecureRandom RANDOM = new SecureRandom();

    enum Role { HOST("host"), GUEST("guest");
        final String wire;
        Role(String wire) { this.wire = wire; }
    }
    enum Purpose { HOST_PROOF("host-proof"), GUEST_PROOF("guest-proof"),
        HOST_TX("host-tx"), GUEST_TX("guest-tx");
        final String wire;
        Purpose(String wire) { this.wire = wire; }
    }

    private NexusHandshake() {}

    private static byte[] ascii(String value) {
        return value.getBytes(StandardCharsets.US_ASCII);
    }

    static String newNonce() {
        byte[] nonce = new byte[32];
        RANDOM.nextBytes(nonce);
        return ENCODER.encodeToString(nonce);
    }

    private static byte[] decode32(String value) {
        if (value == null || value.length() != 43 || !value.matches("[A-Za-z0-9_-]+"))
            throw new IllegalArgumentException("invalid encoding");
        byte[] bytes = DECODER.decode(value);
        if (bytes.length != 32 || !ENCODER.encodeToString(bytes).equals(value))
            throw new IllegalArgumentException("noncanonical encoding");
        return bytes;
    }

    private static void append(ByteArrayOutputStream out, byte[] bytes) {
        out.write(bytes, 0, bytes.length);
    }

    private static void field(ByteArrayOutputStream out, String value) {
        if (value == null || value.length() > 128 || !value.matches("[A-Za-z0-9:_-]{1,128}"))
            throw new IllegalArgumentException("invalid context");
        byte[] bytes = ascii(value);
        out.write(bytes.length);
        append(out, bytes);
    }

    static final class Context {
        private final byte[] transcript;
        Context(String room, String link, String host, String guest, String hostNonce, String guestNonce) {
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            append(out, DOMAIN);
            field(out, room);
            field(out, link);
            field(out, host);
            field(out, guest);
            if (host.equals(guest)) throw new IllegalArgumentException("identical peers");
            append(out, decode32(hostNonce));
            append(out, decode32(guestNonce));
            transcript = out.toByteArray();
        }
        byte[] transcript() { return transcript.clone(); }
    }

    private static Mac hmac(byte[] key) throws GeneralSecurityException {
        Mac mac = Mac.getInstance("HmacSHA256");
        mac.init(new SecretKeySpec(key, "HmacSHA256"));
        return mac;
    }

    /** RFC 5869 HKDF-SHA256, one output block (32 bytes); caller owns/wipes result. */
    static byte[] derive(byte[] linkKey, Context context, Purpose purpose) throws GeneralSecurityException {
        if (linkKey == null || linkKey.length != 32 || context == null || purpose == null)
            throw new IllegalArgumentException("invalid key derivation inputs");
        byte[] prk = hmac(context.transcript).doFinal(linkKey);
        try {
            Mac expand = hmac(prk);
            expand.update(ascii("DSRM-NEXUS-v1/" + purpose.wire));
            expand.update((byte) 1);
            return expand.doFinal();
        } finally {
            Arrays.fill(prk, (byte) 0);
        }
    }

    static String makeProof(byte[] key, Context context, Role role) throws GeneralSecurityException {
        if (key == null || key.length != 32 || context == null || role == null)
            throw new IllegalArgumentException("invalid proof inputs");
        Mac mac = hmac(key);
        mac.update(context.transcript);
        mac.update(ascii(role.wire));
        byte[] proof = mac.doFinal();
        try { return ENCODER.encodeToString(proof); }
        finally { Arrays.fill(proof, (byte) 0); }
    }

    static boolean verifyProof(byte[] key, Context context, Role role, String proof)
            throws GeneralSecurityException {
        try {
            return MessageDigest.isEqual(decode32(makeProof(key, context, role)), decode32(proof));
        } catch (IllegalArgumentException e) {
            return false;
        }
    }
}

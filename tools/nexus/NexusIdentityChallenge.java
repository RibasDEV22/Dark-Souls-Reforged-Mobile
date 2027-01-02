package com.dsrnative.app;

import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.util.Base64;

/** Shared fixed-width diagnostic transcript. Native signer independently checks domain and binding. */
final class NexusIdentityChallenge {
    private static final byte[] DOMAIN="DSRM-NEXUS-IDENTITY-v1\0".getBytes(StandardCharsets.US_ASCII);
    static final int LENGTH=97;
    private static byte[] decode(String value,int size) {
        if(value==null || value.length()!=(size*4+2)/3 || !value.matches("[A-Za-z0-9_-]+"))
            throw new IllegalArgumentException("invalid challenge encoding");
        byte[] b=Base64.getUrlDecoder().decode(value);
        if(b.length!=size || !Base64.getUrlEncoder().withoutPadding().encodeToString(b).equals(value))
            throw new IllegalArgumentException("invalid challenge encoding");
        return b;
    }
    static byte[] transcript(String network,String node,String challengeId,String nonce) {
        if(network==null || !network.matches("[0-9a-f]{16}") || network.equals("0000000000000000") ||
           node==null || !node.matches("[0-9a-f]{10}") || node.equals("0000000000"))
            throw new IllegalArgumentException("invalid identity binding");
        return ByteBuffer.allocate(LENGTH).put(DOMAIN).put(network.getBytes(StandardCharsets.US_ASCII))
                .put(node.getBytes(StandardCharsets.US_ASCII)).put(decode(challengeId,16)).put(decode(nonce,32)).array();
    }
    private NexusIdentityChallenge(){}
}

package com.dsrnative.app;

import java.security.*;
import java.security.spec.NamedParameterSpec;
import java.security.spec.X509EncodedKeySpec;
import java.util.Arrays;
import java.util.Base64;
import javax.crypto.KeyAgreement;
import javax.security.auth.DestroyFailedException;

/** Single-use X25519 via the platform JCA provider; never serializes the private key.
 * Authentication is supplied by the trusted WSS master with current identity leases. */
final class NexusPeerExchange implements AutoCloseable {
    private static final byte[] PREFIX={0x30,0x2a,0x30,0x05,0x06,0x03,0x2b,0x65,0x6e,0x03,0x21,0};
    private static final Base64.Encoder ENCODER=Base64.getUrlEncoder().withoutPadding();
    private KeyPair keys;
    private final String publicKey;
    NexusPeerExchange() throws GeneralSecurityException {
        KeyPairGenerator generator=KeyPairGenerator.getInstance("XDH");
        generator.initialize(new NamedParameterSpec("X25519"));
        keys=generator.generateKeyPair();
        byte[] encoded=keys.getPublic().getEncoded();
        if(encoded==null||encoded.length!=44||!Arrays.equals(PREFIX,Arrays.copyOf(encoded,12))){
            close();throw new GeneralSecurityException("unexpected X25519 public key format");
        }
        publicKey=ENCODER.encodeToString(Arrays.copyOfRange(encoded,12,44));
    }
    String publicKey(){return publicKey;}
    byte[] derive(String peerPublicKey) throws GeneralSecurityException {
        if(keys==null)throw new GeneralSecurityException("exchange consumed");
        try{
            if(peerPublicKey==null||!peerPublicKey.matches("[A-Za-z0-9_-]{43}")||peerPublicKey.equals(publicKey))
                throw new GeneralSecurityException("invalid peer public key");
            byte[] raw=Base64.getUrlDecoder().decode(peerPublicKey);
            if(raw.length!=32||!ENCODER.encodeToString(raw).equals(peerPublicKey))
                throw new GeneralSecurityException("noncanonical peer public key");
            byte[] der=Arrays.copyOf(PREFIX,44);System.arraycopy(raw,0,der,12,32);
            PublicKey peer=KeyFactory.getInstance("XDH").generatePublic(new X509EncodedKeySpec(der));
            KeyAgreement agreement=KeyAgreement.getInstance("XDH");
            agreement.init(keys.getPrivate());agreement.doPhase(peer,true);
            byte[] secret=agreement.generateSecret();
            if(secret.length!=32||MessageDigest.isEqual(secret,new byte[32])){
                Arrays.fill(secret,(byte)0);throw new GeneralSecurityException("invalid X25519 shared secret");
            }
            return secret; // caller consumes/wipes via NexusDatagramLink.open
        }finally{close();}
    }
    @Override public void close(){
        if(keys!=null){
            try{keys.getPrivate().destroy();}catch(DestroyFailedException|RuntimeException ignored){}
            keys=null;
        }
    }
}

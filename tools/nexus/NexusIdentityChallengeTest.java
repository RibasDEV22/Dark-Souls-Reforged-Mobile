package com.dsrnative.app;
import java.security.MessageDigest;
import java.util.Base64;
import java.util.Arrays;
public final class NexusIdentityChallengeTest {
    public static void main(String[] args) throws Exception {
        String id="AQEBAQEBAQEBAQEBAQEBAQ",nonce="AgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgI";
        byte[] transcript=NexusIdentityChallenge.transcript("0123456789abcdef","123456789a",id,nonce);
        byte[] digest=MessageDigest.getInstance("SHA-256").digest(transcript);
        if(transcript.length!=97 || !Arrays.equals(digest,Base64.getUrlDecoder().decode("fOwh9x8qlqTOYXRm8g5fHwZGaQ5Pkv3LLyIit1Cz9_U")))
            throw new AssertionError("Java/Server identity transcript mismatch");
        try {
            NexusIdentityChallenge.transcript("0123456789abcdef","123456789a",id+"=",nonce);
            throw new AssertionError("noncanonical challenge accepted");
        } catch(IllegalArgumentException expected) {}
        System.out.println("Server/Java identity transcript vector and strict encoding passed");
    }
}

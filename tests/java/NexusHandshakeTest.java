package com.dsrnative.app;

import java.util.Arrays;
import java.util.Base64;

public final class NexusHandshakeTest {
    private static final String H = "AQEBAQEBAQEBAQEBAQEBAQEBAQEBAQEBAQEBAQEBAQE";
    private static final String G = "AgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgI";
    private static final String HP = "XJbVCuTLfIHGIOiVxgLQixzpD8VScAScsglTOOgxW88";
    private static final String GP = "WqbemxWKQ10lFDMu9zqOi2vhlMk-v0z4plyJRPeDp-o";

    private static void check(boolean ok) {
        if (!ok) throw new AssertionError("Nexus v1 interoperability failure");
    }
    private static byte[] hex(String value) {
        byte[] out = new byte[value.length()/2];
        for (int i=0; i<out.length; i++) out[i]=(byte)Integer.parseInt(value.substring(i*2,i*2+2),16);
        return out;
    }
    private static void rejects(Runnable action) {
        try { action.run(); } catch (IllegalArgumentException e) { return; }
        throw new AssertionError("invalid context accepted");
    }
    private static NexusHandshake.Context context(String room, String link, String host, String guest,
            String hn, String gn) {
        return new NexusHandshake.Context(room,link,host,guest,hn,gn);
    }
    public static void main(String[] args) throws Exception {
        byte[] secret = new byte[32];
        Arrays.fill(secret,(byte)7);
        NexusHandshake.Context c = context("room-1","link-1","host-1","guest-1",H,G);
        String[] expected = {
            "01d4e154b2ff4afeeeb7489fc584bdcb80c042e830762a95931e52597b741d56",
            "71efee36d9a7e03c4be058dbd62ed4063519a08a74a5b8bfb38297e2f02b4a8e",
            "43194ab0cd8966571ef3ef0102cefc0ea11ac633df31dbd7af4c4ada68b6d685",
            "0d50791a318b24c18ba6a2d21d98e6de4d47de622c7f385fa00f0eb91d59df9c"
        };
        for (NexusHandshake.Purpose p : NexusHandshake.Purpose.values()) {
            byte[] k = NexusHandshake.derive(secret,c,p);
            check(Arrays.equals(k,hex(expected[p.ordinal()])));
            Arrays.fill(k,(byte)0);
        }
        byte[] hk = NexusHandshake.derive(secret,c,NexusHandshake.Purpose.HOST_PROOF);
        byte[] gk = NexusHandshake.derive(secret,c,NexusHandshake.Purpose.GUEST_PROOF);
        check(HP.equals(NexusHandshake.makeProof(hk,c,NexusHandshake.Role.HOST)));
        check(GP.equals(NexusHandshake.makeProof(gk,c,NexusHandshake.Role.GUEST)));
        check(NexusHandshake.verifyProof(hk,c,NexusHandshake.Role.HOST,HP));
        check(NexusHandshake.verifyProof(gk,c,NexusHandshake.Role.GUEST,GP));
        check(!NexusHandshake.verifyProof(gk,c,NexusHandshake.Role.GUEST,HP));
        check(!NexusHandshake.verifyProof(hk,c,NexusHandshake.Role.GUEST,HP));
        check(!NexusHandshake.verifyProof(hk,c,NexusHandshake.Role.HOST,HP+"="));
        check(!NexusHandshake.verifyProof(hk,c,NexusHandshake.Role.HOST,HP.substring(0,42)+"9"));
        check(!NexusHandshake.verifyProof(hk,c,NexusHandshake.Role.HOST,null));
        for (NexusHandshake.Context changed : new NexusHandshake.Context[] {
            context("room-2","link-1","host-1","guest-1",H,G),
            context("room-1","link-2","host-1","guest-1",H,G),
            context("room-1","link-1","host-2","guest-1",H,G),
            context("room-1","link-1","host-1","guest-2",H,G),
            context("room-1","link-1","host-1","guest-1",G,G),
            context("room-1","link-1","host-1","guest-1",H,H)
        }) {
            byte[] k = NexusHandshake.derive(secret,changed,NexusHandshake.Purpose.HOST_PROOF);
            check(!NexusHandshake.verifyProof(k,changed,NexusHandshake.Role.HOST,HP));
            check(!NexusHandshake.verifyProof(hk,changed,NexusHandshake.Role.HOST,HP));
            Arrays.fill(k,(byte)0);
        }
        rejects(() -> context("room-1","link-1","host-1","host-1",H,G));
        rejects(() -> context("room-1","link-1","host-1","guest-1",H+"=",G));
        rejects(() -> context("room-1","link-1","host-1","guest-1",H.substring(0,42)+"F",G));
        rejects(() -> context("a".repeat(129),"link-1","host-1","guest-1",H,G));
        rejects(() -> context("røom","link-1","host-1","guest-1",H,G));
        String a = NexusHandshake.newNonce(), b = NexusHandshake.newNonce();
        check(a.length()==43 && Base64.getUrlDecoder().decode(a).length==32 && !a.equals(b));
        Arrays.fill(secret,(byte)0); Arrays.fill(hk,(byte)0); Arrays.fill(gk,(byte)0);
        System.out.println("Nexus v1 Node.js interoperability vectors passed");
    }
}

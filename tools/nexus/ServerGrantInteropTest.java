package com.dsrnative.app;

import java.io.BufferedReader;
import java.io.InputStreamReader;
import java.nio.charset.StandardCharsets;
import java.util.Arrays;
import java.util.Base64;

/** Child process for test-issued-grant.mjs. Never run with real credentials. */
public final class ServerGrantInteropTest {
    private static void check(boolean value) { if(!value) throw new AssertionError("grant integration failed"); }
    public static void main(String[] args) throws Exception {
        if(System.console()!=null || args.length!=0) throw new IllegalStateException("private test IPC only");
        BufferedReader in=new BufferedReader(new InputStreamReader(System.in,StandardCharsets.US_ASCII));
        String[] fields=new String[6];
        for(int i=0;i<fields.length;i++) fields[i]=in.readLine();
        byte[] key=Base64.getUrlDecoder().decode(in.readLine());
        var ctx=new NexusHandshake.Context(fields[0],fields[1],fields[2],fields[3],fields[4],fields[5]);
        byte[] hp=null,gp=null;
        try(var a=new NexusDatagramLinkTest.Udp();var b=new NexusDatagramLinkTest.Udp()) {
            a.connect(b); b.connect(a);
            hp=NexusHandshake.derive(key,ctx,NexusHandshake.Purpose.HOST_PROOF);
            gp=NexusHandshake.derive(key,ctx,NexusHandshake.Purpose.GUEST_PROOF);
            String hostProof=NexusHandshake.makeProof(hp,ctx,NexusHandshake.Role.HOST);
            String guestProof=NexusHandshake.makeProof(gp,ctx,NexusHandshake.Role.GUEST);
            try(var host=NexusDatagramLink.open(a,key.clone(),ctx,NexusHandshake.Role.HOST);
                var guest=NexusDatagramLink.open(b,key.clone(),ctx,NexusHandshake.Role.GUEST)) {
                long start=System.nanoTime();
                while((!host.isReady() || !guest.isReady()) && System.nanoTime()-start<2_000_000_000L) {
                    host.poll(); guest.poll(); Thread.sleep(2);
                }
                check(host.isReady() && guest.isReady());
                byte[] payload={1,2,3,4};
                check(host.send(1,payload));
                check(Arrays.equals(NexusDatagramLinkTest.await(guest).payload,payload));
                check(guest.send(3,payload));
                check(Arrays.equals(NexusDatagramLinkTest.await(host).payload,payload));
            }
            // ONLY the parent test process receives this ephemeral response through
            // a private stdout pipe. It must never print or persist the response.
            System.out.print(hostProof+"\n"+guestProof+"\n");
        } finally {
            for(byte[] b:new byte[][]{key,hp,gp}) if(b!=null) Arrays.fill(b,(byte)0);
        }
    }
}

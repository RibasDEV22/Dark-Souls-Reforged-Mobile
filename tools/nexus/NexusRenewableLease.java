package com.dsrnative.app;

import java.io.IOException;
import java.util.function.LongSupplier;

/** Worker-owned authorization for one TCP key epoch; renews only on a bound
 * WSS reply. It does not derive keys or extend the absolute key lifetime. */
final class NexusRenewableLease {
    private static final long MS=1_000_000L, MAX_MS=8000, HARD_MS=60000;
    private static final long EARLIEST_NS=2_100*MS, REFRESH_WINDOW_NS=4_500*MS;
    private final String id,generation;
    private final LongSupplier clock;
    private final long hardDeadline;
    private long deadline,lastApplied,requestedAt;
    private int seq;
    private boolean refreshing,revoked;
    private String pendingNonce;

    static String boundLink(String link){return link+":rl1";}
    NexusRenewableLease(String id,String generation,long offered,long ttl,long hardTtl,LongSupplier clock)throws IOException{
        if(clock==null||id==null||!id.matches("[A-Za-z0-9_-]{43}")||generation==null||
                !generation.matches("[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}")||
                ttl<1500||ttl>MAX_MS||hardTtl!=HARD_MS)throw new IOException("invalid renewable lease");
        this.id=id;this.generation=generation;this.clock=clock;
        lastApplied=clock.getAsLong();
        if(lastApplied-offered<0)throw new IOException("invalid grant clock");
        deadline=offered+ttl*MS;hardDeadline=offered+HARD_MS*MS;
        if(deadline-lastApplied<500*MS)throw new IOException("initial lease too short");
    }
    LongSupplier clock(){return clock;}
    synchronized long deadline(){return deadline;}
    long hardDeadline(){return hardDeadline;}
    synchronized int sequence(){return seq;}
    String id(){return id;}
    String generation(){return generation;}
    synchronized void revoke(){if(!revoked)deadline=clock.getAsLong();revoked=true;refreshing=false;pendingNonce=null;}
    synchronized void check()throws IOException{
        long now=clock.getAsLong();
        if(revoked||now-deadline>=0||now-hardDeadline>=0){revoke();throw new IOException("authorization expired");}
    }
    synchronized boolean beginRefresh()throws IOException{
        check();long now=clock.getAsLong();
        if(refreshing||seq>=32||hardDeadline-deadline<500*MS||
                now-lastApplied<EARLIEST_NS||deadline-now>REFRESH_WINDOW_NS)return false;
        refreshing=true;return true;
    }
    synchronized int request(String nonce)throws IOException{
        check();
        if(!refreshing||pendingNonce!=null||nonce==null||!nonce.matches("[A-Za-z0-9_-]{43}")){
            revoke();throw new IOException("invalid renewal request");
        }
        pendingNonce=nonce;requestedAt=clock.getAsLong();return seq+1;
    }
    synchronized void accept(String pairId,String linkGeneration,int next,String nonce,long ttl)throws IOException{
        check();long now=clock.getAsLong();
        if(!refreshing||pendingNonce==null||!id.equals(pairId)||!generation.equals(linkGeneration)||
                next!=seq+1||!pendingNonce.equals(nonce)||ttl<1500||ttl>MAX_MS){
            revoke();throw new IOException("unbound renewal response");
        }
        // Anchor to the local request send, not receipt; never exceed the first
        // OFFER's absolute hard deadline, and never revive an expired grant.
        long candidate=requestedAt+ttl*MS;
        if(candidate-hardDeadline>0)candidate=hardDeadline;
        if(candidate-deadline<=0||candidate-now<500*MS){
            revoke();throw new IOException("renewal did not extend authorization");
        }
        deadline=candidate;seq=next;lastApplied=now;refreshing=false;pendingNonce=null;
    }
}

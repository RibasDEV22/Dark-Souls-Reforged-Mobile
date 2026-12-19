package com.dsrnative.app;

import android.content.Context;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import java.util.function.Consumer;

/** Server-validated connection lease; encrypted remembered grant is separate. */
final class DeveloperModeManager {
    // TEMPORARY: disable this single switch when central developer auth returns.
    static final boolean TEMPORARY_LOCAL_AUTH = false;
    private static final String LOCAL_CODE_SHA256 = "3df121be2a55146615e9b0c791061f15c59957ec220b84b93bfd262df5068e64";
    private boolean localLease;
    private long nextLocalAttempt;
    private final Handler main=new Handler(Looper.getMainLooper());
    private final DeveloperGrantStore store;
    private String grant;
    private long expires;
    private int request;
    private boolean resuming;
    private Consumer<Boolean> pending;
    private Runnable revoked,granted;
    private final Runnable timeout=this::lock;
    private final Runnable requestTimeout=()->{ Consumer<Boolean> cb=pending; pending=null; request=0;resuming=false;if(cb!=null)cb.accept(false); };
    DeveloperModeManager(Context context){store=new DeveloperGrantStore(context);grant=store.read();}
    void onRevoked(Runnable callback){revoked=callback;}
    void onGranted(Runnable callback){granted=callback;}
    boolean active(){return expires>SystemClock.elapsedRealtime();}
    boolean remoteActive(){return !localLease&&active();}
    boolean renewDue(){return !TEMPORARY_LOCAL_AUTH&&grant!=null&&pending==null&&expires-SystemClock.elapsedRealtime()<120000;}
    boolean unlockLocal(String code,Consumer<Boolean> callback){
        if(!TEMPORARY_LOCAL_AUTH||pending!=null||active())return false;
        long now=SystemClock.elapsedRealtime();
        if(now<nextLocalAttempt){callback.accept(false);return true;}
        nextLocalAttempt=now+2000;
        boolean accepted=false;
        if(code!=null&&code.length()==32){
            try{
                byte[] actual=java.security.MessageDigest.getInstance("SHA-256")
                    .digest(code.getBytes(java.nio.charset.StandardCharsets.UTF_8));
                byte[] expected=new byte[32];
                for(int i=0;i<expected.length;i++)
                    expected[i]=(byte)Integer.parseInt(LOCAL_CODE_SHA256.substring(i*2,i*2+2),16);
                accepted=java.security.MessageDigest.isEqual(actual,expected);
            }catch(java.security.NoSuchAlgorithmException ignored){}
        }
        if(!accepted){callback.accept(false);return true;}
        localLease=true;
        expires=now+3600000L;
        main.removeCallbacks(timeout);main.postDelayed(timeout,3600000L);
        callback.accept(true);
        if(granted!=null)granted.run();
        return true;
    }
    // A socket failure must never revoke an independent local lease.
    void lockRemote(){if(!localLease)lock();}
    String remembered(){return grant;}
    boolean begin(Consumer<Boolean> callback){return begin(callback,false);}
    boolean beginResume(Consumer<Boolean> callback){return grant!=null&&begin(callback,true);}
    private boolean begin(Consumer<Boolean> callback,boolean restore){
        if(pending!=null||(!restore&&active()))return false;
        pending=callback;resuming=restore;main.postDelayed(requestTimeout,10000);return true;
    }
    void setRequest(int value){request=value;}
    boolean unsupported(int req){if(req==0||req!=request||!resuming)return false;requestTimeout.run();main.removeCallbacks(requestTimeout);return true;}
    void response(int req,boolean authorized,int ttl,String rememberedGrant){
        if(req==0||req!=request)return;
        request=0;boolean restore=resuming;resuming=false;
        Consumer<Boolean> cb=pending;pending=null;main.removeCallbacks(requestTimeout);
        if(!authorized){if(restore)forget();lock();if(cb!=null)cb.accept(false);return;}
        if(cb==null)return;
        int seconds=Math.max(0,Math.min(3600,ttl));
        if(seconds==0){lock();cb.accept(false);return;}
        boolean was=active();
        if(DeveloperGrantStore.valid(rememberedGrant)){grant=rememberedGrant;store.write(grant);}
        expires=SystemClock.elapsedRealtime()+seconds*1000L;
        main.removeCallbacks(timeout);main.postDelayed(timeout,seconds*1000L);
        cb.accept(true);
        if(!was&&granted!=null)granted.run();
    }
    void forget(){grant=null;store.clear();}
    void lock(){
        boolean was=expires!=0;expires=0;localLease=false;request=0;resuming=false;
        Consumer<Boolean> cb=pending;pending=null;
        main.removeCallbacks(timeout);main.removeCallbacks(requestTimeout);
        if(was&&revoked!=null)revoked.run();
        if(cb!=null)cb.accept(false);
    }
}

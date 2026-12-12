package com.dsrnative.app;

import android.graphics.PixelFormat;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.text.TextUtils;
import android.view.*;
import android.widget.*;
import java.io.*;
import java.security.MessageDigest;
import java.time.Instant;
import java.util.*;
import java.util.concurrent.*;
import okhttp3.*;
import org.json.*;

/** Foreground release notifications only. Never downloads or installs APKs. */
final class ReforgedUpdater {
    private static final String API="https://api.github.com/repos/RibasDEV22/Dark-Souls-Reforged-Mobile/releases?per_page=20";
    private static final String APK="Dark-Souls-Reforged-Mobile.apk";
    private static final long INTERVAL=5*60*1000L;
    private final GameActivity activity;
    private final Handler main=new Handler(Looper.getMainLooper());
    private final ExecutorService worker=Executors.newSingleThreadExecutor();
    private final OkHttpClient http=new OkHttpClient.Builder().followRedirects(false).followSslRedirects(false)
            .connectTimeout(10,TimeUnit.SECONDS).readTimeout(15,TimeUnit.SECONDS).callTimeout(30,TimeUnit.SECONDS).build();
    private volatile boolean closed;
    private volatile Call activeCall;
    private boolean resumed,checking,manualRequested;
    private long nextCheck;
    private String dismissed;
    // Accessed only on the worker.
    private String installedDigest,etag;
    private Release cached;
    private Release pending;
    private LinearLayout panel;
    private String displayed;
    private final Runnable poll=this::poll;
    private final Runnable promptRetry=this::maybePrompt;

    ReforgedUpdater(GameActivity a){
        activity=a;
        dismissed=a.getSharedPreferences("reforged_updater",0).getString("dismissed_digest","");
    }
    private static final class Release {
        final String title,digest;
        final long uploaded,published,id;
        final boolean beta;
        Release(String title,String digest,long uploaded,long published,long id,boolean beta){
            this.title=title;this.digest=digest;this.uploaded=uploaded;
            this.published=published;this.id=id;this.beta=beta;
        }
    }
    void onResume(){
        if(closed||BuildConfig.DEBUG)return;
        resumed=true;
        poll();
        maybePrompt();
    }
    void onPause(){
        resumed=false;
        main.removeCallbacks(poll);
        main.removeCallbacks(promptRetry);
        detach();
    }
    void reposition(){detach();maybePrompt();}
    int bannerOffset(){return panel==null?0:Math.max(dp(76),panel.getHeight()+dp(8));}
    private void poll(){
        main.removeCallbacks(poll);
        if(closed||!resumed||BuildConfig.DEBUG)return;
        long now=SystemClock.elapsedRealtime();
        if(now>=nextCheck&&!checking)check(false);
        main.postDelayed(poll,Math.max(1000,nextCheck-SystemClock.elapsedRealtime()));
    }
    void manual(){
        if(closed)return;
        if(BuildConfig.DEBUG){toast(Strings.t("up_dev_disabled"));return;}
        toast(Strings.t("up_checking"));
        check(true);
    }
    private void toast(String text){
        if(resumed)Toast.makeText(activity,text,Toast.LENGTH_SHORT).show();
    }
    private void check(boolean manual){
        manualRequested|=manual;
        if(checking)return;
        checking=true;
        nextCheck=SystemClock.elapsedRealtime()+INTERVAL;
        worker.execute(()->{
            Release found=null;boolean failed=false;
            try{found=findRelease();}catch(Exception e){
                failed=true;android.util.Log.w("ReforgedUpdater","Release check failed",e);
            }
            Release result=found;boolean error=failed;
            main.post(()->{
                if(closed||activity.isDestroyed()||activity.isFinishing())return;
                checking=false;
                boolean user=manualRequested;manualRequested=false;
                if(!error){
                    pending=result;
                    if(user&&result!=null){
                        dismissed="";
                        activity.getSharedPreferences("reforged_updater",0).edit().remove("dismissed_digest").apply();
                    }
                }
                if(user&&(error||result==null))toast(Strings.t(error?"up_failed":"up_none"));
                maybePrompt();
                if(resumed)poll();
            });
        });
    }
    void maybePrompt(){
        main.removeCallbacks(promptRetry);
        if(closed||!resumed||BuildConfig.DEBUG)return;
        if(pending==null||pending.digest.equals(dismissed))return;
        if(panel!=null&&pending.digest.equals(displayed))return;
        if(!activity.hasWindowFocus()||!activity.updateVisible())return;
        detach();
        if(!attach(pending))main.postDelayed(promptRetry,1000);
    }
    private int dp(float v){return Math.round(v*activity.getResources().getDisplayMetrics().density);}
    private boolean attach(Release release){
        View decor=activity.getWindow().getDecorView();
        if(decor.getWindowToken()==null||decor.getWidth()<=0)return false;
        WindowInsets in=decor.getRootWindowInsets();
        DisplayCutout cutout=in==null?null:in.getDisplayCutout();
        int left=cutout==null?0:cutout.getSafeInsetLeft();
        int right=cutout==null?0:cutout.getSafeInsetRight();
        int top=cutout==null?0:cutout.getSafeInsetTop();
        int width=Math.min(dp(300),Math.max(dp(160),(decor.getWidth()-left-right)*40/100));
        LinearLayout root=new LinearLayout(activity);
        root.setOrientation(LinearLayout.HORIZONTAL);
        root.setGravity(Gravity.CENTER_VERTICAL);
        root.setPadding(dp(10),dp(7),dp(5),dp(7));
        root.setBackground(EnhancedDialog.shape(activity,0xf021192e,8,0xff8263b5));
        LinearLayout labels=new LinearLayout(activity);
        labels.setOrientation(LinearLayout.VERTICAL);
        TextView heading=EnhancedDialog.text(activity,Strings.t(release.beta?"up_beta_notice":"up_release_notice"),14,0xffe0caff);
        TextView title=EnhancedDialog.text(activity,release.title,12,SettingsMenu.TEXT);
        title.setMaxLines(2);title.setEllipsize(TextUtils.TruncateAt.END);
        labels.addView(heading);labels.addView(title);
        root.addView(labels,new LinearLayout.LayoutParams(0,-2,1));
        TextView close=EnhancedDialog.action(activity,"×",false);
        close.setContentDescription(Strings.t("up_close_notice"));
        close.setMinWidth(dp(44));close.setMinHeight(dp(44));
        close.setTextSize(22);
        close.setOnClickListener(v->{
            dismissed=release.digest;
            activity.getSharedPreferences("reforged_updater",0).edit().putString("dismissed_digest",dismissed).apply();
            detach();
            maybePrompt();
        });
        root.addView(close,new LinearLayout.LayoutParams(-2,-2));
        WindowManager.LayoutParams lp=new WindowManager.LayoutParams(width,-2,
                WindowManager.LayoutParams.TYPE_APPLICATION_SUB_PANEL,
                WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE|WindowManager.LayoutParams.FLAG_NOT_TOUCH_MODAL
                        |WindowManager.LayoutParams.FLAG_SPLIT_TOUCH|WindowManager.LayoutParams.FLAG_LAYOUT_IN_SCREEN,
                PixelFormat.TRANSLUCENT);
        lp.token=decor.getWindowToken();
        lp.gravity=Gravity.TOP|Gravity.RIGHT;
        lp.layoutInDisplayCutoutMode=WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
        lp.x=right+dp(8);lp.y=top+dp(8);
        try{
            activity.getWindowManager().addView(root,lp);
            panel=root;displayed=release.digest;
            activity.announcementBannerChanged();
            root.post(()->{if(panel==root)activity.announcementBannerChanged();});return true;
        }catch(RuntimeException e){return false;}
    }
    private void detach(){
        LinearLayout old=panel;panel=null;displayed=null;
        if(old!=null){try{activity.getWindowManager().removeViewImmediate(old);}catch(RuntimeException ignored){}
            activity.announcementBannerChanged();}
    }
    void close(){
        closed=true;onPause();
        Call call=activeCall;if(call!=null)call.cancel();
        worker.shutdownNow();main.removeCallbacksAndMessages(null);
    }
    private Release findRelease()throws Exception{
        if(installedDigest==null)installedDigest=hashInstalled();
        Request.Builder request=new Request.Builder().url(API).header("Accept","application/vnd.github+json")
                .header("X-GitHub-Api-Version","2022-11-28").header("User-Agent","Reforged-Updater");
        if(etag!=null)request.header("If-None-Match",etag);
        Call call=http.newCall(request.build());activeCall=call;
        try(Response response=call.execute()){
            if(response.code()==304)return cached;
            if(!response.isSuccessful()||response.body()==null)throw new IOException("GitHub "+response.code());
            JSONArray list=new JSONArray(readLimited(response.body().byteStream(),2*1024*1024));
            ArrayList<Release> releases=new ArrayList<>();
            for(int i=0;i<list.length();i++){
                JSONObject r=list.optJSONObject(i);
                if(r==null||r.optBoolean("draft")||r.optString("tag_name").isEmpty())continue;
                long published=timestamp(r.optString("published_at"));
                JSONArray assets=r.optJSONArray("assets");
                if(published<=0||assets==null)continue;
                for(int j=0;j<assets.length();j++){
                    JSONObject a=assets.optJSONObject(j);
                    if(a==null||!APK.equals(a.optString("name"))||!"uploaded".equals(a.optString("state"))||a.optLong("size")<=0)continue;
                    String digest=a.optString("digest").toLowerCase(Locale.ROOT);
                    long uploaded=timestamp(a.optString("created_at"));
                    if(!digest.matches("sha256:[0-9a-f]{64}")||uploaded<=0)continue;
                    String title=r.optString("name","").trim();
                    if(title.isEmpty())title=r.optString("tag_name");
                    releases.add(new Release(title.substring(0,Math.min(150,title.length())),digest,
                            uploaded,published,r.optLong("id"),r.optBoolean("prerelease")));
                }
            }
            // Exact APK identity prevents announcing the installed release, even if published later.
            long baseline=BuildConfig.UPDATER_BUILT_AT;
            for(Release r:releases)if(r.digest.equals(installedDigest))baseline=Math.max(baseline,r.uploaded);
            Release newest=null;
            for(Release r:releases){
                if(r.digest.equals(installedDigest)||r.uploaded<=baseline)continue;
                if(newest==null||r.published>newest.published||(r.published==newest.published&&r.id>newest.id))newest=r;
            }
            cached=newest;etag=response.header("ETag");return cached;
        }finally{activeCall=null;}
    }
    private static long timestamp(String value){
        try{return Instant.parse(value).toEpochMilli();}catch(RuntimeException e){return 0;}
    }
    private String hashInstalled()throws Exception{
        MessageDigest sha=MessageDigest.getInstance("SHA-256");
        try(InputStream in=new FileInputStream(activity.getApplicationInfo().sourceDir)){
            byte[] buffer=new byte[65536];int n;
            while((n=in.read(buffer))!=-1){
                if(closed||Thread.currentThread().isInterrupted())throw new InterruptedIOException();
                sha.update(buffer,0,n);
            }
        }
        StringBuilder hex=new StringBuilder("sha256:");
        for(byte b:sha.digest())hex.append(String.format(Locale.ROOT,"%02x",b&255));
        return hex.toString();
    }
    private static String readLimited(InputStream in,int max)throws IOException{
        ByteArrayOutputStream out=new ByteArrayOutputStream();byte[] buffer=new byte[8192];int n;
        while((n=in.read(buffer))!=-1){if(out.size()+n>max)throw new IOException("Oversized metadata");out.write(buffer,0,n);}
        return out.toString("UTF-8");
    }
}

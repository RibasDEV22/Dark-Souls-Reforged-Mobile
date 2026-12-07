package com.dsrnative.app;

import android.app.Activity;
import android.content.Intent;
import android.content.pm.PackageInfo;
import android.content.pm.PackageManager;
import android.content.pm.Signature;
import android.net.Uri;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.provider.Settings;
import android.widget.Toast;
import android.widget.TextView;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.view.View;
import java.io.*;
import java.security.MessageDigest;
import java.util.*;
import java.util.concurrent.*;
import okhttp3.*;
import org.json.*;

/** Official-release updater. All network and APK verification work runs outside the UI thread. */
final class ReforgedUpdater {
    private static final String REPO="RibasDEV22/Dark-Souls-Reforged-Mobile";
    private static final String APK="Dark-Souls-Reforged-Mobile.apk";
    private static final String API="https://api.github.com/repos/"+REPO+"/releases?per_page=20";
    private static final long MAX_APK=256L*1024*1024;
    private static final int REQ_PERMISSION=4811,REQ_INSTALL=4812;
    private final GameActivity activity;
    private final Handler main=new Handler(Looper.getMainLooper());
    private final ExecutorService worker=Executors.newSingleThreadExecutor();
    private final OkHttpClient http=new OkHttpClient.Builder().followRedirects(false).followSslRedirects(false)
            .connectTimeout(12,TimeUnit.SECONDS).readTimeout(30,TimeUnit.SECONDS).callTimeout(5,TimeUnit.MINUTES).build();
    private volatile boolean closed,cancelled;
    private volatile Call activeCall;
    private boolean checked,checking,manualRequested,busy,held,readyToInstall;
    private final Runnable promptRetry=this::maybePrompt;
    private String shown="";
    private Release pending,installing;
    private EnhancedDialog dialog;
    private TextView progressLabel;
    private ProgressBar progressBar;
    ReforgedUpdater(GameActivity a){activity=a;}
    private static final class Release {
        final String title,build,notes,sha,url;final long size;
        Release(String title,String build,String notes,String sha,String url,long size){
            this.title=title;this.build=build;this.notes=notes;this.sha=sha;this.url=url;this.size=size;
        }
    }
    void onResume(){
        if(closed||BuildConfig.DEBUG)return;
        if(!checked){checked=true;check(false);}
        if(busy&&readyToInstall){permissionOrInstall();return;}
        maybePrompt();
    }
    void manual(){
        if(closed||busy||dialog!=null)return;
        if(BuildConfig.DEBUG){toast(Strings.t("up_dev_disabled"));return;}
        if(!activity.updateSafe()){toast(Strings.t("up_busy"));return;}
        toast(Strings.t("up_checking"));check(true);
    }
    private void toast(String text){Toast.makeText(activity,text,Toast.LENGTH_LONG).show();}
    private void post(Runnable r){main.post(()->{if(!closed&&!activity.isDestroyed()&&!activity.isFinishing())r.run();});}
    private void check(boolean manual){
        manualRequested|=manual;
        if(checking)return;
        checking=true;
        worker.execute(()->{
            Release found=null;boolean failed=false;
            try{found=findRelease();}catch(Exception e){failed=true;android.util.Log.w("ReforgedUpdater","Release check failed",e);}
            Release result=found;boolean error=failed;
            post(()->{
                checking=false;
                boolean user=manualRequested;manualRequested=false;
                if(!error)pending=result;
                if(user){
                    if(error){toast(Strings.t("up_failed"));return;}
                    if(result==null){toast(Strings.t("up_none"));return;}
                    if(activity.updateSafe())prompt(result);else toast(Strings.t("up_busy"));
                }else if(!error)maybePrompt();
            });
        });
    }
    void maybePrompt(){
        main.removeCallbacks(promptRetry);
        if(closed||BuildConfig.DEBUG||busy||checking||dialog!=null||pending==null||shown.equals(pending.build))return;
        if(!activity.updateSafe()||!activity.hasWindowFocus()||!SettingsMenu.canAutoUpdate()){
            if(activity.updateVisible())main.postDelayed(promptRetry,1500);
            return;
        }
        prompt(pending);
    }
    private void hold(boolean value){
        if(held==value)return;
        SettingsMenu.updaterHeld(value);held=value;
    }
    private void prompt(Release release){
        if(dialog!=null||busy||!activity.updateSafe()||!UpdateBuild.newer(release.build,BuildConfig.VERSION_NAME))return;
        shown=release.build;hold(true);
        String message=Strings.t("up_available",release.title)+"\n"+
                Strings.t("up_installed",BuildConfig.VERSION_NAME)+"\n"+
                Strings.t("up_new_build",release.build)+"\n\n"+
                Strings.t("up_changes")+"\n"+release.notes+"\n\n"+
                Strings.t("up_mp_warning")+"\n\n"+Strings.t("up_install_note");
        EnhancedDialog d=new EnhancedDialog.Builder(activity).setTitle(Strings.t("up_title")).setMessage(message)
                .setCancelable(false).setPositiveButton(Strings.t("up_now"),null)
                .setNegativeButton(Strings.t("up_later"),null).create();
        dialog=d;
        d.setOnDismissListener(ignored->{if(dialog==d){dialog=null;if(!busy)hold(false);}});
        GameActivity.showImmersive(d);
        d.getButton(EnhancedDialog.BUTTON_POSITIVE).setOnClickListener(v->{
            if(!activity.updateSafe()){d.dismiss();toast(Strings.t("up_busy"));return;}
            busy=true;cancelled=false;installing=release;d.dismiss();dialog=null;download(release);
        });
    }
    private void download(Release release){
        LinearLayout content=new LinearLayout(activity);content.setOrientation(LinearLayout.VERTICAL);
        progressLabel=EnhancedDialog.text(activity,Strings.t("up_download"),15,SettingsMenu.TEXT);
        progressBar=new ProgressBar(activity,null,android.R.attr.progressBarStyleHorizontal);progressBar.setMax(100);
        content.addView(progressLabel);content.addView(progressBar,new LinearLayout.LayoutParams(-1,-2));
        EnhancedDialog d=new EnhancedDialog.Builder(activity).setTitle(Strings.t("up_title"))
                .setView(content).setCancelable(false).setNegativeButton(Strings.t("up_cancel_download"),null).create();
        dialog=d;GameActivity.showImmersive(d);
        d.getButton(EnhancedDialog.BUTTON_NEGATIVE).setOnClickListener(v->{
            cancelled=true;
            v.setEnabled(false);
            Call call=activeCall;if(call!=null)call.cancel();
            if(progressLabel!=null)progressLabel.setText(Strings.t("up_cancel_download"));
        });
        worker.execute(()->{
            try{
                downloadVerified(release);
                post(()->{
                    if(cancelled){finish(Strings.t("up_cancelled"));return;}
                    readyToInstall=true;
                    if(activity.updateVisible())permissionOrInstall();
                });
            }catch(Exception e){
                android.util.Log.w("ReforgedUpdater","Update download/verification failed",e);
                post(()->finish(Strings.t(cancelled?"up_cancelled":"up_failed")));
            }
        });
    }
    private void dismiss(){EnhancedDialog d=dialog;dialog=null;if(d!=null)d.dismiss();}
    private void permissionOrInstall(){
        if(closed||!activity.updateVisible())return;
        if(cancelled){finish(Strings.t("up_cancelled"));return;}
        if(!activity.updateSafe()){finish(Strings.t("up_busy"));return;}
        readyToInstall=false;dismiss();
        if(!activity.getPackageManager().canRequestPackageInstalls()){
            try{
                toast(Strings.t("up_permission"));
                activity.startActivityForResult(new Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,
                        Uri.parse("package:"+activity.getPackageName())),REQ_PERMISSION);
            }catch(RuntimeException e){finish(Strings.t("up_failed"));}
        }else launchInstaller();
    }
    private void launchInstaller(){
        if(installing==null||!UpdateApkProvider.file(activity).isFile()){finish(Strings.t("up_failed"));return;}
        try{
            Uri uri=UpdateApkProvider.uri(activity);
            Intent i=new Intent(Intent.ACTION_INSTALL_PACKAGE).setData(uri)
                    .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
                    .putExtra(Intent.EXTRA_RETURN_RESULT,true);
            i.setClipData(android.content.ClipData.newRawUri("Reforged update",uri));
            activity.startActivityForResult(i,REQ_INSTALL);
        }catch(RuntimeException e){finish(Strings.t("up_failed"));}
    }
    boolean activityResult(int request,int result){
        if(request==REQ_PERMISSION){
            if(busy&&activity.getPackageManager().canRequestPackageInstalls())launchInstaller();
            else finish(Strings.t("up_cancelled"));
            return true;
        }
        if(request==REQ_INSTALL){
            // Android replaces the running APK/process on success; do not kill the old
            // process before the OS has committed installation. If it remains alive,
            // release the game on cancellation and offer the same release again manually.
            finish(result==Activity.RESULT_OK?null:Strings.t("up_cancelled"));
            if(result==Activity.RESULT_OK)activity.finishAndRemoveTask();
            return true;
        }
        return false;
    }
    private void finish(String message){
        dismiss();busy=false;readyToInstall=false;cancelled=false;installing=null;progressLabel=null;progressBar=null;hold(false);
        try{activity.revokeUriPermission(UpdateApkProvider.uri(activity),Intent.FLAG_GRANT_READ_URI_PERMISSION);}catch(RuntimeException ignored){}
        File cached=UpdateApkProvider.file(activity);if(cached.exists()&&!cached.delete())android.util.Log.w("ReforgedUpdater","Could not clear update cache");
        if(message!=null)toast(message);
    }
    void close(){
        closed=true;Call call=activeCall;if(call!=null)call.cancel();
        worker.shutdownNow();main.removeCallbacksAndMessages(null);dismiss();
        if(held)try{hold(false);}catch(RuntimeException|UnsatisfiedLinkError ignored){}
    }

    private Release findRelease()throws Exception{
        Request req=new Request.Builder().url(API).header("Accept","application/vnd.github+json")
                .header("X-GitHub-Api-Version","2022-11-28").header("User-Agent","Reforged-Updater").build();
        Call call=http.newCall(req);activeCall=call;
        try(Response response=call.execute()){
            if(!response.isSuccessful()||response.body()==null)throw new IOException("GitHub "+response.code());
            JSONArray list=new JSONArray(readLimited(response.body().byteStream(),2*1024*1024));
            Release newest=null;
            for(int i=0;i<list.length();i++){
                JSONObject value=list.optJSONObject(i);if(value==null)continue;
                try{
                    Release candidate=parseRelease(value);
                    if(candidate!=null&&UpdateBuild.newer(candidate.build,BuildConfig.VERSION_NAME)&&
                            (newest==null||UpdateBuild.newer(candidate.build,newest.build)))newest=candidate;
                }catch(JSONException ignored){}
            }
            return newest;
        }finally{activeCall=null;}
    }
    private static String readLimited(InputStream in,int max)throws IOException{
        ByteArrayOutputStream out=new ByteArrayOutputStream();byte[] buffer=new byte[8192];int n;
        while((n=in.read(buffer))!=-1){if(out.size()+n>max)throw new IOException("Oversized metadata");out.write(buffer,0,n);}
        return out.toString("UTF-8");
    }
    private static Release parseRelease(JSONObject r)throws JSONException{
        if(r.optBoolean("draft")||r.optBoolean("prerelease"))return null;
        String body=r.optString("body","").trim();int begin=body.lastIndexOf("$[");
        if(begin<0||!body.endsWith("]$")||body.length()-begin>8192)return null;
        JSONObject m=new JSONObject(body.substring(begin+2,body.length()-2).trim());
        String build=m.optString("build"),sha=m.optString("sha256").toLowerCase(Locale.ROOT);
        if(!UpdateBuild.valid(build)||!sha.matches("[0-9a-f]{64}"))return null;
        JSONArray changes=m.optJSONArray("changes");
        if(changes==null||changes.length()<1||changes.length()>12)return null;
        StringBuilder notes=new StringBuilder();
        for(int i=0;i<changes.length();i++){
            Object raw=changes.get(i);if(!(raw instanceof String))return null;
            String line=((String)raw).trim();
            if(line.isEmpty()||line.length()>240||line.equals("REPLACE WITH RELEASE NOTES"))return null;
            if(i>0)notes.append('\n');notes.append("• ").append(line);
        }
        JSONArray assets=r.optJSONArray("assets");if(assets==null)return null;
        for(int i=0;i<assets.length();i++){
            JSONObject a=assets.optJSONObject(i);
            if(a==null||!APK.equals(a.optString("name"))||!"uploaded".equals(a.optString("state"))||
                    !("sha256:"+sha).equalsIgnoreCase(a.optString("digest")))continue;
            long size=a.optLong("size",-1);String url=a.optString("browser_download_url");
            HttpUrl parsed=HttpUrl.parse(url);
            if(size<1||size>MAX_APK||parsed==null||!officialAsset(parsed))continue;
            String title=r.optString("name",r.optString("tag_name",build));
            if(title.length()>150)title=title.substring(0,150);
            return new Release(title,build,notes.toString(),sha,url,size);
        }
        return null;
    }
    private static boolean officialAsset(HttpUrl u){
        return u.isHttps()&&u.port()==443&&u.username().isEmpty()&&u.password().isEmpty()&&
                "github.com".equals(u.host())&&u.encodedPath().startsWith("/"+REPO+"/releases/download/")&&
                u.encodedPath().endsWith("/"+APK);
    }
    private static boolean permittedRedirect(HttpUrl u){
        return u!=null&&u.isHttps()&&u.port()==443&&u.username().isEmpty()&&u.password().isEmpty()&&
                (officialAsset(u)||"release-assets.githubusercontent.com".equals(u.host())||
                        "objects.githubusercontent.com".equals(u.host()));
    }
    private Response openDownload(String url)throws IOException{
        HttpUrl next=HttpUrl.parse(url);if(next==null||!officialAsset(next))throw new IOException("Invalid asset URL");
        for(int i=0;i<6;i++){
            if(closed||cancelled)throw new IOException("Cancelled");
            Call call=http.newCall(new Request.Builder().url(next).header("User-Agent","Reforged-Updater").build());
            activeCall=call;Response response=call.execute();
            if(response.isRedirect()){
                String location=response.header("Location");HttpUrl target=location==null?null:next.resolve(location);
                response.close();
                if(!permittedRedirect(target))throw new IOException("Untrusted redirect");
                next=target;continue;
            }
            if(response.isSuccessful()&&response.body()!=null)return response;
            int code=response.code();response.close();throw new IOException("APK HTTP "+code);
        }
        throw new IOException("Too many redirects");
    }
    private void downloadVerified(Release release)throws Exception{
        File target=UpdateApkProvider.file(activity),dir=target.getParentFile();
        if(!dir.isDirectory()&&!dir.mkdirs())throw new IOException("Cannot create update cache");
        if(target.exists()&&!target.delete())throw new IOException("Cannot clear stale update cache");
        File temp=new File(dir,"download.apk");
        if(temp.exists()&&!temp.delete())throw new IOException("Cannot remove partial APK");
        try{
            MessageDigest digest=MessageDigest.getInstance("SHA-256");long bytes=0,last=0;
            try(Response response=openDownload(release.url);
                InputStream in=response.body().byteStream();FileOutputStream out=new FileOutputStream(temp)){
                byte[] buffer=new byte[65536];int n;
                while((n=in.read(buffer))!=-1){
                    if(closed||cancelled||Thread.currentThread().isInterrupted())throw new IOException("Cancelled");
                    bytes+=n;if(bytes>release.size)throw new IOException("APK size mismatch");
                    out.write(buffer,0,n);digest.update(buffer,0,n);
                    long now=SystemClock.elapsedRealtime();
                    if(now-last>=250){last=now;int percent=(int)(100*bytes/release.size);
                        post(()->{if(progressBar!=null){progressBar.setProgress(percent);progressLabel.setText(Strings.t("up_download")+" "+percent+"%");}});}
                }
                out.getFD().sync();
            }
            if(cancelled)throw new IOException("Cancelled");
            if(bytes!=release.size||!release.sha.equals(hex(digest.digest())))throw new IOException("APK digest mismatch");
            PackageManager pm=activity.getPackageManager();
            PackageInfo installed=pm.getPackageInfo(activity.getPackageName(),PackageManager.GET_SIGNING_CERTIFICATES);
            PackageInfo archive=pm.getPackageArchiveInfo(temp.getAbsolutePath(),PackageManager.GET_SIGNING_CERTIFICATES);
            if(archive==null||!activity.getPackageName().equals(archive.packageName)||
                    !release.build.equals(archive.versionName)||!UpdateBuild.newer(archive.versionName,installed.versionName)||
                    archive.getLongVersionCode()<=installed.getLongVersionCode()||
                    archive.applicationInfo==null||
                    (archive.applicationInfo.flags&android.content.pm.ApplicationInfo.FLAG_DEBUGGABLE)!=0||
                    archive.signingInfo==null||installed.signingInfo==null||
                    signers(installed.signingInfo.getApkContentsSigners()).isEmpty()||
                    !signers(archive.signingInfo.getApkContentsSigners()).equals(signers(installed.signingInfo.getApkContentsSigners())))
                throw new IOException("APK package, version or signer mismatch");
            if(target.exists()&&!target.delete())throw new IOException("Old update cache");
            if(!temp.renameTo(target))throw new IOException("Cannot stage verified APK");
        }finally{activeCall=null;if(temp.exists())temp.delete();}
    }
    private static Set<String> signers(Signature[] signatures){
        Set<String> result=new HashSet<>();if(signatures!=null)for(Signature signature:signatures)if(signature!=null)result.add(signature.toCharsString());return result;
    }
    private static String hex(byte[] bytes){
        StringBuilder s=new StringBuilder();for(byte b:bytes)s.append(String.format(Locale.ROOT,"%02x",b&255));return s.toString();
    }
}

package com.dsrnative.app;

import android.content.Intent;
import android.net.Uri;
import android.os.Handler;
import android.os.Looper;
import android.widget.Toast;
import java.io.*;
import java.util.*;
import java.util.concurrent.*;
import okhttp3.*;
import org.json.*;

/** Checks GitHub release metadata and opens the official release page on request. */
final class ReforgedUpdater {
    private static final String REPO="RibasDEV22/Dark-Souls-Reforged-Mobile";
    private static final String APK="Dark-Souls-Reforged-Mobile.apk";
    private static final String API="https://api.github.com/repos/"+REPO+"/releases?per_page=20";
    private static final long MAX_APK=256L*1024*1024;
    private final GameActivity activity;
    private final Handler main=new Handler(Looper.getMainLooper());
    private final ExecutorService worker=Executors.newSingleThreadExecutor();
    private final OkHttpClient http=new OkHttpClient.Builder().followRedirects(false).followSslRedirects(false)
            .connectTimeout(12,TimeUnit.SECONDS).readTimeout(30,TimeUnit.SECONDS).callTimeout(5,TimeUnit.MINUTES).build();
    private volatile boolean closed;
    private volatile Call activeCall;
    private boolean checked,checking,manualRequested,held;
    private final Runnable promptRetry=this::maybePrompt;
    private String shown="";
    private Release pending;
    private EnhancedDialog dialog;
    ReforgedUpdater(GameActivity a){activity=a;}
    private static final class Release {
        final String title,build,notes;
        final HttpUrl page;
        Release(String title,String build,String notes,HttpUrl page){
            this.title=title;this.build=build;this.notes=notes;this.page=page;
        }
    }
    void onResume(){
        if(closed||BuildConfig.DEBUG)return;
        if(!checked){checked=true;check(false);}
        maybePrompt();
    }
    void manual(){
        if(closed||dialog!=null)return;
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
        if(closed||BuildConfig.DEBUG||checking||dialog!=null||pending==null||shown.equals(pending.build))return;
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
        if(dialog!=null||!activity.updateSafe()||!UpdateBuild.newer(release.build,BuildConfig.VERSION_NAME))return;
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
        d.setOnDismissListener(ignored->{if(dialog==d){dialog=null;hold(false);}});
        GameActivity.showImmersive(d);
        d.getButton(EnhancedDialog.BUTTON_POSITIVE).setOnClickListener(v->{
            d.dismiss();
            if (!activity.updateSafe()) {
                toast(Strings.t("up_busy"));
                return;
            }
            openRelease(release);
        });
    }

    private void openRelease(Release release) {
        Intent intent = new Intent(Intent.ACTION_VIEW, Uri.parse(release.page.toString()))
                .addCategory(Intent.CATEGORY_BROWSABLE);
        try {
            activity.startActivity(intent);
        } catch (android.content.ActivityNotFoundException | SecurityException e) {
            toast(Strings.t("up_open_failed"));
        }
    }

    void close(){
        closed=true;Call call=activeCall;if(call!=null)call.cancel();
        worker.shutdownNow();main.removeCallbacksAndMessages(null);
        if(dialog!=null)dialog.dismiss();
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
            HttpUrl asset=HttpUrl.parse(url);
            String tag=r.optString("tag_name");
            if(size<1||size>MAX_APK||tag.isEmpty()||tag.equals(".")||tag.equals("..")||asset==null)continue;
            HttpUrl releases=HttpUrl.get("https://github.com/"+REPO+"/releases");
            HttpUrl expectedAsset=releases.newBuilder().addPathSegment("download")
                    .addPathSegment(tag).addPathSegment(APK).build();
            // Compare decoded paths so GitHub can encode slashes in a tag either way.
            if (!asset.isHttps() || asset.port() != 443 || !asset.host().equals(expectedAsset.host())
                    || !asset.username().isEmpty() || !asset.password().isEmpty()
                    || !String.join("/", asset.pathSegments()).equals(String.join("/", expectedAsset.pathSegments()))) {
                continue;
            }
            HttpUrl page=releases.newBuilder().addPathSegment("tag").addPathSegment(tag).build();
            String title=r.optString("name",r.optString("tag_name",build));
            if(title.length()>150)title=title.substring(0,150);
            return new Release(title,build,notes.toString(),page);
        }
        return null;
    }
}

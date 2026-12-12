package com.dsrnative.app;

import android.content.SharedPreferences;
import android.graphics.PixelFormat;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.text.TextUtils;
import android.view.*;
import android.widget.*;
import java.io.IOException;
import java.util.*;
import java.util.concurrent.TimeUnit;
import okhttp3.*;
import org.json.*;

/** Read-only central announcements. Uses the same non-modal Enhanced banner window as the updater. */
final class GlobalAnnouncements {
    private final GameActivity activity;
    private final Handler main = new Handler(Looper.getMainLooper());
    private final SharedPreferences prefs;
    private final LinkedHashSet<String> dismissed = new LinkedHashSet<>();
    private final LinkedHashMap<String, Notice> notices = new LinkedHashMap<>();
    private final OkHttpClient http = new OkHttpClient.Builder().followRedirects(false).followSslRedirects(false)
            .connectTimeout(8,TimeUnit.SECONDS).readTimeout(27,TimeUnit.SECONDS).callTimeout(32,TimeUnit.SECONDS).build();
    private final Runnable poll = this::poll;
    private final Runnable retryBanner = this::render;
    private Call call;
    private boolean foreground, closed, expanded, translated;
    private int generation, failures;
    private String etag, locale, showing;
    private LinearLayout panel;
    private static final class Notice {
        final String id, kind, title, message, translatedTitle, translatedMessage;
        Notice(JSONObject o,String lang) throws JSONException {
            id=o.getString("id"); kind=o.getString("kind"); title=o.getString("title"); message=o.getString("message");
            JSONObject all=o.optJSONObject("translations"), tr=all==null?null:all.optJSONObject(lang);
            translatedTitle=tr==null?"":tr.optString("title","");
            translatedMessage=tr==null?"":tr.optString("message","");
            if(!id.matches("[A-Za-z0-9_-]{43}")||title.length()>200||message.length()>2000||
                    translatedTitle.length()>360||translatedMessage.length()>3200)throw new JSONException("Invalid notice");
        }
        boolean canTranslate(){return !translatedTitle.isEmpty()&&!translatedMessage.isEmpty()&&
                (!title.equals(translatedTitle)||!message.equals(translatedMessage));}
        boolean same(Notice n){return n!=null&&kind.equals(n.kind)&&title.equals(n.title)&&message.equals(n.message)&&
                translatedTitle.equals(n.translatedTitle)&&translatedMessage.equals(n.translatedMessage);}
    }
    GlobalAnnouncements(GameActivity a){
        activity=a;prefs=a.getSharedPreferences("dsrm_announcements",0);
        try{JSONArray saved=new JSONArray(prefs.getString("dismissed","[]"));
            for(int i=Math.max(0,saved.length()-128);i<saved.length();i++){String id=saved.optString(i);if(id.matches("[A-Za-z0-9_-]{43}"))dismissed.add(id);}
        }catch(JSONException ignored){}
    }
    void onResume(){if(closed)return;foreground=true;failures=0;render();main.removeCallbacks(poll);poll();}
    void onPause(){foreground=false;generation++;main.removeCallbacks(poll);main.removeCallbacks(retryBanner);if(call!=null){call.cancel();call=null;}detach();}
    void close(){closed=true;onPause();main.removeCallbacksAndMessages(null);http.dispatcher().cancelAll();http.connectionPool().evictAll();notices.clear();}
    void reposition(){detach();render();}
    void focusChanged(){if(foreground)render();}
    private void poll(){
        if(!foreground||closed||call!=null)return;
        String lang=Strings.itemLanguage().split("-")[0].toLowerCase(Locale.ROOT);
        if(!lang.equals(locale)){locale=lang;etag=null;}
        final int g=generation;final long started=SystemClock.elapsedRealtime();
        HttpUrl url=HttpUrl.get(BuildConfig.MULTIPLAYER_URL.replaceFirst("^wss:","https:")).newBuilder()
                .encodedPath("/v1/announcements").query(null).addQueryParameter("lang",lang).addQueryParameter("wait","1").build();
        Request.Builder req=new Request.Builder().url(url).header("Accept","application/json");
        if(etag!=null)req.header("If-None-Match",etag);
        call=http.newCall(req.build());
        call.enqueue(new Callback(){
            @Override public void onFailure(Call c,IOException e){complete(g,c,null,null,null,false,started);}
            @Override public void onResponse(Call c,Response response){
                try(Response r=response){
                    if(r.code()==304){complete(g,c,null,null,r.header("ETag"),true,started);return;}
                    if(!r.isSuccessful()||r.body()==null)throw new IOException("notice HTTP");
                    if(r.body().contentLength()>512*1024||!r.body().source().request(1))throw new IOException("notice body");
                    java.io.InputStream stream=r.body().byteStream();java.io.ByteArrayOutputStream bytes=new java.io.ByteArrayOutputStream();
                    byte[] chunk=new byte[4096];int n;
                    while((n=stream.read(chunk))!=-1){if(bytes.size()+n>512*1024)throw new IOException("notice too large");bytes.write(chunk,0,n);}
                    JSONObject obj=new JSONObject(bytes.toString("UTF-8"));
                    if(obj.getInt("version")!=1)throw new JSONException("notice version");
                    JSONArray rows=obj.getJSONArray("notices");if(rows.length()>20)throw new JSONException("notice count");
                    LinkedHashMap<String,Notice> result=new LinkedHashMap<>();
                    for(int i=0;i<rows.length();i++){Notice notice=new Notice(rows.getJSONObject(i),lang);result.put(notice.id,notice);}
                    HashSet<String> withdrawn=new HashSet<>();
                    JSONArray removed=obj.optJSONArray("withdrawn");
                    if(removed!=null){if(removed.length()>100)throw new JSONException("withdrawal count");
                        for(int i=0;i<removed.length();i++){String id=removed.getString(i);if(id.matches("[A-Za-z0-9_-]{43}"))withdrawn.add(id);}}
                    complete(g,c,result,withdrawn,r.header("ETag"),true,started);
                }catch(Exception e){complete(g,c,null,null,null,false,started);}
            }
        });
    }
    private void complete(int g,Call c,LinkedHashMap<String,Notice> result,Set<String> withdrawn,String tag,boolean ok,long started){
        main.post(()->{
            if(g!=generation||closed||c!=call)return;call=null;
            if(!foreground)return;
            if(ok){
                failures=0;if(tag!=null)etag=tag;
                if(result!=null){
                    Notice old=showing==null?null:notices.get(showing);
                    int previous=notices.size();
                    if(withdrawn!=null)for(String id:withdrawn)notices.remove(id);
                    for(Notice n:result.values())if(!dismissed.contains(n.id))notices.put(n.id,n);
                    Notice next=showing==null?null:notices.get(showing);
                    if(previous!=notices.size()||(old!=null&&!old.same(next)))detach();
                    render();
                }
            }else failures=Math.min(6,failures+1);
            long delay=ok?Math.max(250,3000-(SystemClock.elapsedRealtime()-started)):Math.min(60000,1000L<<failures);
            main.removeCallbacks(poll);main.postDelayed(poll,delay);
        });
    }
    private int dp(float n){return Math.round(n*activity.getResources().getDisplayMetrics().density);}
    private void dismiss(Notice n){
        notices.remove(n.id);dismissed.add(n.id);while(dismissed.size()>128)dismissed.remove(dismissed.iterator().next());
        prefs.edit().putString("dismissed",new JSONArray(dismissed).toString()).apply();
        showing=null;expanded=false;translated=false;detach();render();
    }
    private String category(Notice n){
        switch(n.kind){case "maintenance":return Strings.t("notice_maintenance");case "update":return Strings.t("notice_update");case "important":return Strings.t("notice_important");default:return Strings.t("notice_info");}
    }
    private TextView button(String text,Runnable action){
        TextView v=EnhancedDialog.action(activity,text,false);v.setMinHeight(dp(40));v.setMinWidth(dp(44));v.setTextSize(12);
        v.setOnClickListener(x->action.run());return v;
    }
    private void render(){
        main.removeCallbacks(retryBanner);
        if(closed||!foreground||!activity.updateVisible())return;
        Notice current=null;int count=0;
        for(Notice n:notices.values())if(!dismissed.contains(n.id)){count++;if(current==null||n.id.equals(showing))current=n;}
        if(current==null){showing=null;detach();return;}
        if(!current.id.equals(showing)){showing=current.id;expanded=false;translated=false;detach();}
        if(panel!=null)return;
        if(!activity.hasWindowFocus()){main.postDelayed(retryBanner,1000);return;}
        View decor=activity.getWindow().getDecorView();
        if(decor.getWindowToken()==null||decor.getWidth()<=0){main.postDelayed(retryBanner,1000);return;}
        WindowInsets in=decor.getRootWindowInsets();DisplayCutout cut=in==null?null:in.getDisplayCutout();
        int left=cut==null?0:cut.getSafeInsetLeft(),right=cut==null?0:cut.getSafeInsetRight(),top=cut==null?0:cut.getSafeInsetTop();
        int available=decor.getWidth()-left-right;
        int width=Math.min(dp(expanded?390:310),Math.max(dp(180),available*(expanded?55:40)/100));
        width=Math.min(width,Math.max(dp(100),available-dp(16)));
        final Notice n=current;
        LinearLayout root=new LinearLayout(activity);root.setOrientation(LinearLayout.VERTICAL);
        root.setPadding(dp(10),dp(5),dp(6),dp(5));
        root.setBackground(EnhancedDialog.shape(activity,0xf021192e,8,"important".equals(n.kind)?0xffd6a26d:0xff8263b5));
        LinearLayout head=new LinearLayout(activity);head.setGravity(Gravity.CENTER_VERTICAL);
        TextView label=EnhancedDialog.text(activity,"DSRM · "+category(n)+(count>1?" · "+count:""),12,0xffe0caff);
        label.setMaxLines(1);label.setEllipsize(TextUtils.TruncateAt.END);
        head.addView(label,new LinearLayout.LayoutParams(0,-2,1));
        TextView close=button("×",()->dismiss(n));close.setTextSize(22);close.setContentDescription(Strings.t("notice_close"));
        head.addView(close,new LinearLayout.LayoutParams(-2,-2));root.addView(head);
        TextView title=EnhancedDialog.text(activity,translated&&n.canTranslate()?n.translatedTitle:n.title,14,0xffe0caff);
        title.setMaxLines(expanded?4:1);title.setEllipsize(TextUtils.TruncateAt.END);root.addView(title);
        TextView text=EnhancedDialog.text(activity,translated&&n.canTranslate()?n.translatedMessage:n.message,12,SettingsMenu.TEXT);
        if(expanded){
            ScrollView scroll=new ScrollView(activity);scroll.setFillViewport(false);scroll.addView(text);
            int max=Math.max(dp(56),Math.min(dp(180),decor.getHeight()/3));
            text.measure(View.MeasureSpec.makeMeasureSpec(Math.max(1,width-dp(22)),View.MeasureSpec.EXACTLY),View.MeasureSpec.makeMeasureSpec(0,View.MeasureSpec.UNSPECIFIED));
            root.addView(scroll,new LinearLayout.LayoutParams(-1,Math.min(max,Math.max(dp(20),text.getMeasuredHeight()+dp(4)))));
        }else{text.setMaxLines(2);text.setEllipsize(TextUtils.TruncateAt.END);root.addView(text);}
        LinearLayout actions=new LinearLayout(activity);actions.setGravity(Gravity.END|Gravity.CENTER_VERTICAL);
        TextView expand=button(expanded?Strings.t("notice_collapse"):Strings.t("notice_expand"),()->{expanded=!expanded;detach();render();});
        actions.addView(expand,new LinearLayout.LayoutParams(0,-2,1));
        if(n.canTranslate()){
            TextView translate=button(translated?Strings.t("notice_original"):Strings.t("notice_translate"),()->{translated=!translated;detach();render();});
            actions.addView(translate,new LinearLayout.LayoutParams(0,-2,1));
        }
        root.addView(actions);
        WindowManager.LayoutParams lp=new WindowManager.LayoutParams(width,-2,WindowManager.LayoutParams.TYPE_APPLICATION_SUB_PANEL,
                WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE|WindowManager.LayoutParams.FLAG_NOT_TOUCH_MODAL|
                WindowManager.LayoutParams.FLAG_SPLIT_TOUCH|WindowManager.LayoutParams.FLAG_LAYOUT_IN_SCREEN,PixelFormat.TRANSLUCENT);
        lp.token=decor.getWindowToken();lp.gravity=Gravity.TOP|Gravity.RIGHT;
        lp.layoutInDisplayCutoutMode=WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
        lp.x=right+dp(8);lp.y=top+dp(8)+activity.updateBannerOffset();
        try{activity.getWindowManager().addView(root,lp);panel=root;}
        catch(RuntimeException e){main.postDelayed(retryBanner,1000);}
    }
    private void detach(){LinearLayout old=panel;panel=null;if(old!=null)try{activity.getWindowManager().removeViewImmediate(old);}catch(RuntimeException ignored){}}
}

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

/** Non-modal announcements and explicit, anonymous installation acknowledgements. */
final class GlobalAnnouncements {
    private final GameActivity activity;
    private final Handler main = new Handler(Looper.getMainLooper());
    private final SharedPreferences prefs;
    private final LinkedHashSet<String> dismissed = new LinkedHashSet<>();
    private final LinkedHashSet<String> pendingAcks = new LinkedHashSet<>();
    private static final long MIN_CONFIRM_MS=5000L;
    // Uptime is monotonic and cannot be shortened by changing the system clock.
    // Both the banner and the Updates tab share the same gate for a notice ID.
    private final Map<String,Long> confirmAfter=new HashMap<>();
    private final String installationId;
    private final Runnable retryAck = this::sendNextAck;
    private Call ackCall;
    private int ackFailures;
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
    private Notice latest;
    private boolean loadedLatest, latestFailed, tabTranslated;
    private java.lang.ref.WeakReference<LinearLayout> latestView=new java.lang.ref.WeakReference<>(null);
    
    private static final class Notice {
        final String id, kind, title, message, translatedTitle, translatedMessage;
        final long sendAt;
        Notice(JSONObject o,String lang) throws JSONException {
            id=o.getString("id"); kind=o.getString("kind"); title=o.getString("title"); message=o.getString("message");sendAt=o.optLong("sendAt",0);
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
        String savedId=prefs.getString("receipt_installation","");
        if(!savedId.matches("[a-f0-9]{32}")){
            savedId=UUID.randomUUID().toString().replace("-","");
            prefs.edit().putString("receipt_installation",savedId).apply();
        }
        installationId=savedId;
        try{JSONArray saved=new JSONArray(prefs.getString("pending_receipts","[]"));
            for(int i=Math.max(0,saved.length()-128);i<saved.length();i++){
                String id=saved.optString(i);if(id.matches("[A-Za-z0-9_-]{43}"))pendingAcks.add(id);
            }
        }catch(JSONException ignored){}
        try{JSONArray saved=new JSONArray(prefs.getString("dismissed","[]"));
            for(int i=Math.max(0,saved.length()-128);i<saved.length();i++){String id=saved.optString(i);if(id.matches("[A-Za-z0-9_-]{43}"))dismissed.add(id);}
        }catch(JSONException ignored){}
    }
    void onResume(){if(closed)return;foreground=true;failures=0;ackFailures=0;etag=null;render();renderLatest();main.removeCallbacks(poll);poll();sendNextAck();}
    void onPause(){foreground=false;confirmAfter.clear();generation++;main.removeCallbacks(poll);main.removeCallbacks(retryBanner);main.removeCallbacks(retryAck);if(call!=null){call.cancel();call=null;}detach();}
    void close(){closed=true;onPause();main.removeCallbacksAndMessages(null);http.dispatcher().cancelAll();http.connectionPool().evictAll();notices.clear();}
    void reposition(){detach();render();}
    void focusChanged(){
        if(!foreground)return;
        if(activity.hasWindowFocus()){render();renderLatest();}
        else{confirmAfter.clear();detach();}
    }
    private void saveAcks(){prefs.edit().putString("pending_receipts",new JSONArray(pendingAcks).toString()).apply();}
    private void sendNextAck(){
        main.removeCallbacks(retryAck);
        if(closed||!foreground||ackCall!=null||pendingAcks.isEmpty())return;
        final String id=pendingAcks.iterator().next();
        HttpUrl url=HttpUrl.get(BuildConfig.MULTIPLAYER_URL.replaceFirst("^wss:","https:")).newBuilder()
                .encodedPath("/v1/announcements/ack").query(null).build();
        JSONObject json=new JSONObject();
        try{json.put("id",id);json.put("device",installationId);}catch(JSONException impossible){return;}
        Request request=new Request.Builder().url(url).post(RequestBody.create(json.toString(),MediaType.get("application/json; charset=utf-8"))).build();
        ackCall=http.newCall(request);
        ackCall.enqueue(new Callback(){
            @Override public void onFailure(Call c,IOException e){finishAck(c,id,false);}
            @Override public void onResponse(Call c,Response response){
                try(Response r=response){
                    // Duplicates are successful; expired or removed notices are terminal.
                    finishAck(c,id,r.isSuccessful()||r.code()==404||r.code()==410);
                }
            }
        });
    }
    private void finishAck(Call c,String id,boolean done){
        main.post(()->{
            if(closed||c!=ackCall)return;
            ackCall=null;
            if(done){pendingAcks.remove(id);saveAcks();ackFailures=0;}
            else ackFailures=Math.min(6,ackFailures+1);
            if(foreground)main.postDelayed(retryAck,done?100:Math.min(60000,1000L<<ackFailures));
        });
    }
    void bindLatest(LinearLayout container){
        latestView=new java.lang.ref.WeakReference<>(container);tabTranslated=false;renderLatest();
    }
    void refreshLatest(){
        if(closed||!foreground)return;
        if(call!=null){call.cancel();call=null;}generation++;
        etag=null;latestFailed=false;main.removeCallbacks(poll);poll();
    }
    private void renderLatest(){
        LinearLayout container=latestView.get();
        if(container==null)return;
        container.removeAllViews();
        Notice n=latest;
        if(n==null){
            container.addView(EnhancedDialog.text(activity,Strings.t(latestFailed?"notice_unavailable":loadedLatest?"notice_empty":"notice_loading"),14,SettingsMenu.TEXT));return;
        }
        container.addView(EnhancedDialog.text(activity,category(n),12,0xffc7a9ef));
        TextView heading=EnhancedDialog.text(activity,tabTranslated&&n.canTranslate()?n.translatedTitle:n.title,18,0xffe0caff);
        heading.setPadding(0,dp(6),0,dp(6));container.addView(heading);
        TextView content=EnhancedDialog.text(activity,tabTranslated&&n.canTranslate()?n.translatedMessage:n.message,14,SettingsMenu.TEXT);
        content.setTextIsSelectable(true);container.addView(content);
        if(n.sendAt>0){TextView date=EnhancedDialog.text(activity,java.text.DateFormat.getDateTimeInstance().format(new Date(n.sendAt)),11,0xffa99bbd);date.setPadding(0,dp(8),0,dp(4));container.addView(date);}
        LinearLayout actions=new LinearLayout(activity);
        if(n.canTranslate()){
            TextView translate=button(tabTranslated?Strings.t("notice_original"):Strings.t("notice_translate"),false,()->{tabTranslated=!tabTranslated;renderLatest();});
            actions.addView(translate,new LinearLayout.LayoutParams(0,-2,1));
        }
        if(!dismissed.contains(n.id)){
            TextView ok=confirmationButton(n);
            actions.addView(ok,new LinearLayout.LayoutParams(0,-2,1));
        }else{
            TextView read=EnhancedDialog.text(activity,Strings.t("notice_seen"),12,0xffa99bbd);read.setGravity(Gravity.CENTER_VERTICAL);
            actions.addView(read,new LinearLayout.LayoutParams(0,-2,1));
        }
        container.addView(actions);
    }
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
            @Override public void onFailure(Call c,IOException e){complete(g,c,null,null,null,null,false,started);}
            @Override public void onResponse(Call c,Response response){
                try(Response r=response){
                    if(r.code()==304){complete(g,c,null,null,null,r.header("ETag"),true,started);return;}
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
                    Notice newest=null;
                    if(obj.has("latest")){
                        JSONObject row=obj.optJSONObject("latest");if(row!=null)newest=new Notice(row,lang);
                    }else for(Notice candidate:result.values())if(newest==null||candidate.sendAt>=newest.sendAt)newest=candidate;
                    complete(g,c,result,withdrawn,newest,r.header("ETag"),true,started);
                }catch(Exception e){complete(g,c,null,null,null,null,false,started);}
            }
        });
    }
    private void complete(int g,Call c,LinkedHashMap<String,Notice> result,Set<String> withdrawn,Notice newest,String tag,boolean ok,long started){
        main.post(()->{
            if(g!=generation||closed||c!=call)return;call=null;
            if(!foreground)return;
            if(ok){
                failures=0;if(tag!=null)etag=tag;
                if(result!=null){
                    boolean changed=!loadedLatest||latestFailed||(latest==null?newest!=null:newest==null||!latest.id.equals(newest.id)||!latest.same(newest));
                    if(latest==null||newest==null||!latest.id.equals(newest.id))tabTranslated=false;
                    latest=newest;loadedLatest=true;latestFailed=false;
                    if(changed)renderLatest();
                    Notice old=showing==null?null:notices.get(showing);
                    int previous=notices.size();
                    if(withdrawn!=null)for(String id:withdrawn){notices.remove(id);confirmAfter.remove(id);}
                    for(Notice n:result.values())if(!dismissed.contains(n.id))notices.put(n.id,n);
                    Notice next=showing==null?null:notices.get(showing);
                    if(previous!=notices.size()||(old!=null&&!old.same(next)))detach();
                    render();
                }
            }else{failures=Math.min(6,failures+1);if(!loadedLatest&&!latestFailed){latestFailed=true;renderLatest();}}
            long delay=ok?Math.max(250,3000-(SystemClock.elapsedRealtime()-started)):Math.min(60000,1000L<<failures);
            main.removeCallbacks(poll);main.postDelayed(poll,delay);
        });
    }
    private int dp(float n){return Math.round(n*activity.getResources().getDisplayMetrics().density);}
    private boolean canConfirm(Notice n){
        Long deadline=confirmAfter.get(n.id);
        return !closed&&foreground&&activity.hasWindowFocus()&&activity.updateVisible()&&
                !dismissed.contains(n.id)&&(notices.containsKey(n.id)||(latest!=null&&n.id.equals(latest.id)))&&
                deadline!=null&&SystemClock.uptimeMillis()>=deadline;
    }
    private void confirm(Notice n){
        // Guard the operation itself, not only the appearance of the button.
        if(!canConfirm(n))return;
        confirmAfter.remove(n.id);
        pendingAcks.add(n.id);while(pendingAcks.size()>128)pendingAcks.remove(pendingAcks.iterator().next());
        notices.remove(n.id);dismissed.add(n.id);while(dismissed.size()>128)dismissed.remove(dismissed.iterator().next());
        // Persist receipt and dismissal together so a process restart cannot drop just one.
        prefs.edit().putString("dismissed",new JSONArray(dismissed).toString())
                .putString("pending_receipts",new JSONArray(pendingAcks).toString()).apply();
        sendNextAck();
        if(n.id.equals(showing)){showing=null;expanded=false;translated=false;detach();main.post(retryBanner);}
        else if(panel!=null){detach();main.post(retryBanner);}
        renderLatest();
    }
    private String category(Notice n){
        switch(n.kind){case "maintenance":return Strings.t("notice_maintenance");case "update":return Strings.t("notice_update");case "important":return Strings.t("notice_important");default:return Strings.t("notice_info");}
    }
    private TextView button(String text,boolean primary,Runnable action){
        TextView v=EnhancedDialog.action(activity,text,primary);v.setMinHeight(dp(36));v.setMinWidth(0);
        v.setPadding(dp(6),dp(4),dp(6),dp(4));v.setTextSize(12);v.setMaxLines(1);
        v.setEllipsize(TextUtils.TruncateAt.END);v.setFocusable(false);
        v.setOnClickListener(x->action.run());return v;
    }
    private TextView confirmationButton(Notice n){
        TextView ok=button("OK · 5s",true,()->confirm(n));
        ok.setMinHeight(dp(40));ok.setMinWidth(dp(80));ok.setGravity(Gravity.CENTER);
        ok.setEnabled(false);ok.setAlpha(0.55f);
        final Runnable tick=new Runnable(){
            @Override public void run(){
                if(closed||!ok.isAttachedToWindow()||dismissed.contains(n.id))return;
                if(!foreground||!activity.hasWindowFocus()||!activity.updateVisible()){
                    ok.setEnabled(false);ok.setAlpha(0.55f);ok.setText("OK · 5s");
                    return;
                }
                if(!ok.isShown()||ok.getWidth()<=0||ok.getHeight()<=0){
                    main.postDelayed(this,100);return;
                }
                long now=SystemClock.uptimeMillis();
                Long deadline=confirmAfter.get(n.id);
                if(deadline==null){deadline=now+MIN_CONFIRM_MS;confirmAfter.put(n.id,deadline);}
                long remaining=Math.max(0L,deadline-now);
                boolean ready=remaining==0&&canConfirm(n);
                ok.setText(ready?"OK":"OK · "+Math.max(1L,(remaining+999L)/1000L)+"s");
                ok.setAlpha(ready?1f:0.55f);ok.setEnabled(ready);
                if(remaining>0)main.postDelayed(this,Math.max(1L,remaining%1000L==0?1000L:remaining%1000L));
            }
        };
        ok.addOnAttachStateChangeListener(new View.OnAttachStateChangeListener(){
            @Override public void onViewAttachedToWindow(View v){main.removeCallbacks(tick);main.post(tick);}
            @Override public void onViewDetachedFromWindow(View v){main.removeCallbacks(tick);}
        });
        return ok;
    }
    private void refreshContent(){detach();main.post(retryBanner);}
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
        int bottom=cut==null?0:cut.getSafeInsetBottom();
        int usableHeight=decor.getHeight()-top-bottom-dp(16);
        if(available<dp(130)||usableHeight<dp(100)){main.postDelayed(retryBanner,1000);return;}
        int width=Math.min(dp(expanded?400:320),Math.max(dp(220),available*(expanded?55:40)/100));
        width=Math.min(width,available-dp(16));
        final Notice n=current;
        LinearLayout root=new LinearLayout(activity);root.setOrientation(LinearLayout.VERTICAL);
        root.setPadding(dp(10),dp(7),dp(10),dp(7));
        root.setBackground(EnhancedDialog.shape(activity,0xf021192e,8,"important".equals(n.kind)?0xffd6a26d:0xff8263b5));
        LinearLayout head=new LinearLayout(activity);head.setGravity(Gravity.CENTER_VERTICAL);
        TextView label=EnhancedDialog.text(activity,"DSRM · "+category(n)+(count>1?" · "+count:""),12,0xffe0caff);
        label.setMaxLines(1);label.setEllipsize(TextUtils.TruncateAt.END);
        head.addView(label,new LinearLayout.LayoutParams(0,-2,1));
        // Keep confirmation above the scrollable message, so it cannot be clipped
        // by long announcements or translated action labels on smaller screens.
        TextView ok=confirmationButton(n);
        LinearLayout.LayoutParams confirmParams=new LinearLayout.LayoutParams(dp(86),dp(40));
        confirmParams.leftMargin=dp(6);head.addView(ok,confirmParams);
        root.addView(head);
        TextView title=EnhancedDialog.text(activity,translated&&n.canTranslate()?n.translatedTitle:n.title,14,0xffe0caff);
        title.setMaxLines(expanded?4:2);title.setEllipsize(TextUtils.TruncateAt.END);
        TextView text=EnhancedDialog.text(activity,translated&&n.canTranslate()?n.translatedMessage:n.message,12,SettingsMenu.TEXT);
        LinearLayout body=new LinearLayout(activity);body.setOrientation(LinearLayout.VERTICAL);
        body.setPadding(0,dp(3),0,dp(6));body.addView(title);
        if(!expanded){text.setMaxLines(2);text.setEllipsize(TextUtils.TruncateAt.END);}
        body.addView(text);
        ScrollView scroll=new ScrollView(activity);scroll.setFillViewport(false);scroll.addView(body);
        int max=Math.max(dp(12),Math.min(dp(expanded?220:100),usableHeight-dp(100)));
        body.measure(View.MeasureSpec.makeMeasureSpec(Math.max(1,width-dp(20)),View.MeasureSpec.EXACTLY),View.MeasureSpec.makeMeasureSpec(0,View.MeasureSpec.UNSPECIFIED));
        root.addView(scroll,new LinearLayout.LayoutParams(-1,Math.min(max,Math.max(dp(20),body.getMeasuredHeight()))));
        LinearLayout actions=new LinearLayout(activity);actions.setGravity(Gravity.END|Gravity.CENTER_VERTICAL);
        TextView expand=button(expanded?Strings.t("notice_collapse"):Strings.t("notice_expand"),false,()->{expanded=!expanded;refreshContent();});
        actions.addView(expand,new LinearLayout.LayoutParams(0,-2,1));
        if(n.canTranslate()){
            TextView translate=button(translated?Strings.t("notice_original"):Strings.t("notice_translate"),false,()->{translated=!translated;refreshContent();});
            actions.addView(translate,new LinearLayout.LayoutParams(0,-2,1));
        }
        root.addView(actions);
        WindowManager.LayoutParams lp=new WindowManager.LayoutParams(width,-2,WindowManager.LayoutParams.TYPE_APPLICATION_SUB_PANEL,
                WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE|WindowManager.LayoutParams.FLAG_NOT_TOUCH_MODAL|
                WindowManager.LayoutParams.FLAG_SPLIT_TOUCH|WindowManager.LayoutParams.FLAG_LAYOUT_IN_SCREEN,PixelFormat.TRANSLUCENT);
        lp.token=decor.getWindowToken();lp.gravity=Gravity.TOP|Gravity.RIGHT;
        lp.layoutInDisplayCutoutMode=WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
        lp.x=right+dp(8);lp.y=top+dp(8);
        try{activity.getWindowManager().addView(root,lp);panel=root;}
        catch(RuntimeException e){main.postDelayed(retryBanner,1000);}
    }
    private void detach(){LinearLayout old=panel;panel=null;if(old!=null)try{activity.getWindowManager().removeViewImmediate(old);}catch(RuntimeException ignored){}}
}

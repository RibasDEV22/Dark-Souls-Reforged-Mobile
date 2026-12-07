package com.dsrnative.app;

import android.graphics.*;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.view.*;
import android.widget.FrameLayout;
import java.util.ArrayList;
import java.util.Locale;

/** Non-interactive pickup feed. Only confirmed local native pickups enter this queue. */
final class PickupNotices {
    private static final long IN=120, HOLD=2600, OUT=180, MOVE=160;
    private static final int MAX=4, PENDING=64;
    private final GameActivity activity;
    private final Handler ui=new Handler(Looper.getMainLooper());
    private Feed feed;
    private FrameLayout panel;
    private boolean active;
    private NativeItemResolver resolver;
    private java.io.File resolverDir;
    PickupNotices(GameActivity activity){this.activity=activity;}
    private final Runnable poll=new Runnable(){
        @Override public void run(){
            if(!active)return;
            if(resolver!=null)resolver.warmUp();
            try{
                int[] data=SettingsMenu.nativePickupNotices();
                if(data!=null&&data.length%3==0&&activity.hasWindowFocus()){
                    for(int i=0;i<data.length;i+=3){
                        if(data[i+1]>0&&attach())feed.add(data[i],data[i+1],data[i+2]);
                    }
                }
            }catch(UnsatisfiedLinkError ignored){}
            if(active)ui.postDelayed(this,150);
        }
    };
    void prepare(){
        java.io.File dir=activity.itemResourceDir();
        if(resolver==null||!dir.equals(resolverDir)){
            if(resolver!=null)resolver.close();
            resolverDir=dir;resolver=new NativeItemResolver(dir,ui);
        }
        resolver.warmUp();
    }
    void start(){
        if(active)return;active=true;
        prepare();
        try{SettingsMenu.nativePickupNotices();}catch(UnsatisfiedLinkError ignored){}
        ui.post(poll);
    }
    void stop(){
        active=false;ui.removeCallbacks(poll);detach();
        try{SettingsMenu.nativePickupNotices();}catch(UnsatisfiedLinkError ignored){}
    }
    void close(){
        stop();
        if(resolver!=null){resolver.close();resolver=null;resolverDir=null;}
    }
    private int dp(float n){return Math.round(n*activity.getResources().getDisplayMetrics().density);}
    private boolean attach(){
        if(panel!=null)return true;
        View decor=activity.getWindow().getDecorView();
        if(decor.getWindowToken()==null||decor.getWidth()<=0)return false;
        int right=0,top=0,left=0;
        WindowInsets in=decor.getRootWindowInsets();
        if(android.os.Build.VERSION.SDK_INT>=28&&in!=null&&in.getDisplayCutout()!=null){
            right=in.getDisplayCutout().getSafeInsetRight();top=in.getDisplayCutout().getSafeInsetTop();
            left=in.getDisplayCutout().getSafeInsetLeft();
        }
        int width=Math.max(1,Math.min(dp(270),(decor.getWidth()-left-right)*36/100));
        WindowManager.LayoutParams lp=new WindowManager.LayoutParams(width,dp(29*MAX+4),
            WindowManager.LayoutParams.TYPE_APPLICATION_PANEL,
            WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE|WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE,
            PixelFormat.TRANSLUCENT);
        lp.token=decor.getWindowToken();lp.gravity=Gravity.TOP|Gravity.RIGHT;lp.x=right+dp(10);lp.y=top+dp(8);
        FrameLayout root=new FrameLayout(activity);
        root.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO_HIDE_DESCENDANTS);
        Feed f=new Feed();root.addView(f,new FrameLayout.LayoutParams(-1,-1));
        try{activity.getWindowManager().addView(root,lp);panel=root;feed=f;return true;}
        catch(RuntimeException e){return false;}
    }
    private void detach(){
        FrameLayout old=panel;panel=null;feed=null;
        if(old!=null)try{activity.getWindowManager().removeViewImmediate(old);}catch(RuntimeException ignored){}
    }
    private static final class Entry{
        final int id;long qty,created,expires,moved;
        NativeItemResolver.Item item;
        boolean ready;
        Shader shade;
        String label;
        float labelWidth=-1;
        float from,to;
        Entry(int id,int qty){this.id=id;this.qty=qty;}
        float y(long now){float t=ease((now-moved)/(float)MOVE);return from+(to-from)*t;}
    }
    private static float ease(float t){t=Math.max(0,Math.min(1,t));return t*t*(3-2*t);}
    private final class Feed extends View{
        final ArrayList<Entry> rows=new ArrayList<>(),pending=new ArrayList<>();
        final Paint p=new Paint(Paint.ANTI_ALIAS_FLAG);
        final RectF iconRect=new RectF();
        final Typeface face=Typeface.create("serif",Typeface.NORMAL);
        Feed(){super(activity);setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO);}
        @Override protected void onSizeChanged(int w,int h,int ow,int oh){
            for(Entry e:rows){e.shade=null;e.label=null;}
        }
        void add(int id,int qty,int iconCandidate){
            long now=SystemClock.uptimeMillis();
            for(Entry e:rows)if(e.id==id&&now<e.expires+OUT){
                e.qty=Math.min(999999999L,e.qty+qty);e.label=null;e.expires=now+HOLD;invalidate();return;
            }
            for(Entry e:pending)if(e.id==id){e.qty=Math.min(999999999L,e.qty+qty);return;}
            if(pending.size()<PENDING){
                Entry entry=new Entry(id,qty);pending.add(entry);
                // Do not display invented artwork while the original texture loads.
                entry.item=NativeItemResolver.fallback(name(id),null);
                if(resolver!=null)resolver.resolve(id,iconCandidate,entry.item,item->{
                    if(feed!=this)return;
                    entry.item=item;entry.ready=true;entry.shade=null;entry.label=null;
                    advance(SystemClock.uptimeMillis());invalidate();
                });
                else entry.ready=true;
            }
            advance(now);invalidate();
        }
        void advance(long now){
            boolean changed=false;
            for(int i=rows.size()-1;i>=0;i--)if(now>=rows.get(i).expires+OUT){rows.remove(i);changed=true;}
            while(rows.size()<MAX&&!pending.isEmpty()&&pending.get(0).ready){
                Entry e=pending.remove(0);e.created=now;e.expires=now+IN+HOLD;e.from=-dp(12);e.to=0;e.moved=now;
                rows.add(0,e);changed=true;
            }
            if(changed)for(int i=0;i<rows.size();i++){
                Entry e=rows.get(i);e.from=e.y(now);e.to=dp(29*i);e.moved=now;
            }
        }
        @Override protected void onDraw(Canvas c){
            super.onDraw(c);long now=SystemClock.uptimeMillis();advance(now);
            if(rows.isEmpty()){if(feed==this&&pending.isEmpty())ui.post(()->{if(feed==this&&rows.isEmpty()&&pending.isEmpty())detach();});return;}
            for(int i=rows.size()-1;i>=0;i--){
                Entry e=rows.get(i);float a=ease((now-e.created)/(float)IN);
                if(now>=e.expires)a*=1-ease((now-e.expires)/(float)OUT);
                c.save();c.translate(0,e.y(now)+dp(2));
                int layer=c.saveLayerAlpha(0,0,getWidth(),dp(27),Math.round(a*255));
                if(e.shade==null)e.shade=NativeItemResolver.shade(getWidth());
                p.setStyle(Paint.Style.FILL);p.setShader(e.shade);c.drawRect(0,0,getWidth(),dp(26),p);p.setShader(null);
                p.setColor(0x737c6c4c);p.setStrokeWidth(Math.max(1,dp(.5f)));c.drawLine(dp(8),dp(25),getWidth(),dp(25),p);
                iconRect.set(dp(10),dp(2),dp(32),dp(24));
                if(e.item.icon!=null){
                    p.setColor(Color.WHITE);p.setFilterBitmap(true);c.drawBitmap(e.item.icon,null,iconRect,p);
                }
                p.setStyle(Paint.Style.FILL);p.setTypeface(face);p.setTextSize(dp(13));p.setColor(0xffe6ddc8);
                p.setShadowLayer(dp(1),0,dp(1),Color.BLACK);
                if(e.label==null){
                    String suffix=" (x"+e.qty+")";
                    float space=Math.max(0,getWidth()-dp(39)-p.measureText(suffix));
                    e.label=android.text.TextUtils.ellipsize(e.item.name,new android.text.TextPaint(p),space,android.text.TextUtils.TruncateAt.END).toString()+suffix;
                }
                c.drawText(e.label,dp(35),dp(13)-(p.ascent()+p.descent())/2,p);p.clearShadowLayer();
                c.restoreToCount(layer);c.restore();
            }
            postInvalidateOnAnimation();
        }
    }
    private static String name(int code){
        boolean pt="pt".equals(Strings.itemLanguage());
        int cat=code>>>28,id=code&0xfffffff;
        if(cat==4){
            switch(id){
                case 380:return pt?"Entulho":"Rubbish";
                case 500:return pt?"Humanidade":"Humanity";
                case 501:return pt?"Humanidades Gêmeas":"Twin Humanities";
                case 1000:return pt?"Fragmento de Titanita":"Titanite Shard";
                default:break;
            }
        }
        String category=cat==0?(pt?"Arma":"Weapon"):cat==1?(pt?"Armadura":"Armor"):cat==2?(pt?"Anel":"Ring"):(pt?"Item":"Item");
        return category+" #"+id;
    }
}

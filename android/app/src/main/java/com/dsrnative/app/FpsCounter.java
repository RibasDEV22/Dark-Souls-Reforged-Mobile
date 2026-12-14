package com.dsrnative.app;

import android.app.Activity;
import android.graphics.PixelFormat;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Typeface;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.view.Gravity;
import android.view.View;
import android.view.WindowManager;

import java.util.Locale;

/**
 * The FPS counter (settings menu, fps_counter): a small label at the top centre of the screen, in its own
 * transparent window that Android's compositor puts over the game. It counts the frames the game presents (native
 * code) and updates twice a second, so the game's rendering does no extra work for it.
 */
public final class FpsCounter {
    private FpsCounter() {}

    private static final Handler sHandler = new Handler(Looper.getMainLooper());
    private static Panel sView;
    private static long memoryReadAt;
    private static volatile int memoryMb;
    private static final java.util.concurrent.atomic.AtomicBoolean memoryReading = new java.util.concurrent.atomic.AtomicBoolean();
    private static final java.util.concurrent.ExecutorService memoryWorker =
        java.util.concurrent.Executors.newSingleThreadExecutor(task -> {
            Thread thread = new Thread(task,"dsr-fps-memory");
            thread.setDaemon(true);
            return thread;
        });

    private static void sampleMemory(){
        if(!memoryReading.compareAndSet(false,true))return;
        memoryWorker.execute(() -> {
            try(java.io.BufferedReader reader = new java.io.BufferedReader(new java.io.FileReader("/proc/self/status"))){
                for(String line;(line=reader.readLine())!=null;){
                    if(!line.startsWith("VmRSS:"))continue;
                    memoryMb=Integer.parseInt(line.substring(6).trim().split("\\s+")[0])/1024;
                    break;
                }
            }catch(java.io.IOException|NumberFormatException ignored){memoryMb=0;}
            finally{memoryReading.set(false);}
        });
    }

    /** One lightweight Canvas surface: no nested views or layout passes on a sample tick. */
    private static final class Panel extends View {
        private static final int BACK=0xE6101014, INSET=0xD91A1921, EDGE=0xFF514064;
        private final Paint paint=new Paint(Paint.ANTI_ALIAS_FLAG);
        private final android.graphics.RectF rect=new android.graphics.RectF();
        private final android.graphics.Path trace=new android.graphics.Path();
        private final Typeface number=Typeface.create("sans-serif-condensed",Typeface.BOLD);
        private final Typeface label=Typeface.create("sans-serif-medium",Typeface.NORMAL);
        private final float density, fontScale;
        private final boolean expanded;
        private int[] samples;
        private String rate="—", low="—", frame="—", cpu="—", gpu="—", rss="—", output="—", power="—";

        Panel(Activity activity,boolean expanded){
            super(activity);
            this.expanded=expanded;
            density=getResources().getDisplayMetrics().density;
            fontScale=getResources().getDisplayMetrics().scaledDensity/density;
            setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO);
        }
        private String fg="DSRM";
        void compact(String value,String status){if(!value.equals(rate)||!status.equals(fg)){rate=value;fg=status;invalidate();}}
        void update(String value,String status,String low,String frame,String cpu,String gpu,String rss,String output,String power,int[] samples){
            this.rate=value;this.fg=status;this.low=low;this.frame=frame;this.cpu=cpu;this.gpu=gpu;
            this.rss=rss;this.output=output;this.power=power;this.samples=samples;
            invalidate();
        }
        @Override protected void onMeasure(int w,int h){
            setMeasuredDimension(resolveSize(Math.round((expanded?278:104)*density),w),
                    resolveSize(Math.round((expanded?132:39)*density),h));
        }
        private void box(Canvas c,float l,float t,float r,float b,float radius,int color){
            rect.set(l,t,r,b);paint.setColor(color);paint.setStyle(Paint.Style.FILL);
            c.drawRoundRect(rect,radius,radius,paint);
        }
        private void rule(Canvas c,float x,float y,float x2,float y2,int color,float width){
            paint.setColor(color);paint.setStrokeWidth(width);paint.setStyle(Paint.Style.STROKE);
            c.drawLine(x,y,x2,y2,paint);paint.setStyle(Paint.Style.FILL);
        }
        private void text(Canvas c,String value,float x,float baseline,float size,int color,Typeface face,float maxWidth){
            paint.setStyle(Paint.Style.FILL);paint.setColor(color);paint.setTypeface(face);
            paint.setTextSize(size*Math.min(1.15f,fontScale));
            float measured=paint.measureText(value);
            if(measured>maxWidth&&maxWidth>0)paint.setTextSize(paint.getTextSize()*maxWidth/measured);
            c.drawText(value,x,baseline,paint);
        }
        private void metric(Canvas c,String name,String value,float x,float y,float width){
            text(c,name,x,y,8,AmethystUi.DIM,label,width);
            text(c,value,x,y+14,12,AmethystUi.TEXT,number,width);
        }
        @Override protected void onDraw(Canvas c){
            super.onDraw(c);
            int save=c.save();c.scale(density,density);
            float w=getWidth()/density,h=getHeight()/density;
            if(w<12||h<12){c.restoreToCount(save);return;}
            box(c,1,1,w-1,h-1,7,BACK);
            paint.setColor(EDGE);paint.setStyle(Paint.Style.STROKE);paint.setStrokeWidth(1);
            rect.set(1,1,w-1,h-1);c.drawRoundRect(rect,7,7,paint);paint.setStyle(Paint.Style.FILL);
            box(c,3,6,5,h-6,1,AmethystUi.ACCENT);
            if(!expanded){
                text(c,rate,12,27,25,AmethystUi.TEXT,number,49);
                text(c,"FPS",65,16,9,AmethystUi.ACCENT,label,w-69);
                text(c,fg,65,29,8,AmethystUi.DIM,label,w-69);
            }else{
                text(c,rate,12,33,29,AmethystUi.TEXT,number,57);
                text(c,"FPS",72,18,10,AmethystUi.ACCENT,label,42);
                text(c,fg,72,31,8,AmethystUi.DIM,label,63);
                metric(c,"REAL 1%",low,146,13,50);
                metric(c,"REAL FRAME",frame,208,13,w-215);
                rule(c,12,41,w-12,41,EDGE,.7f);
                metric(c,"CPU",cpu,12,53,74);
                metric(c,"GPU",gpu,101,53,74);
                metric(c,"RSS",rss,190,53,w-197);
                text(c,output,12,80,9,AmethystUi.DIM,label,110);
                text(c,power,146,80,9,AmethystUi.DIM,label,w-154);
                box(c,12,87,w-12,h-9,4,INSET);
                graph(c,16,90,w-16,h-13);
            }
            c.restoreToCount(save);
        }
        private void graph(Canvas c,float l,float t,float r,float b){
            if(r<=l||b<=t)return;
            // Graph retains the original 0–50 ms range and samples, with a 16.7 ms guide.
            float guide=b-(b-t)*(16.667f/50f);
            rule(c,l,guide,r,guide,0x665B4A72,.65f);
            if(samples==null||samples.length<4)return;
            trace.reset();
            for(int i=2;i<samples.length;i++){
                float x=l+(r-l)*(i-2)/(samples.length-3);
                float y=b-(b-t)*Math.max(0,Math.min(1,samples[i]/50000f));
                if(i==2)trace.moveTo(x,y);else trace.lineTo(x,y);
            }
            paint.setColor(AmethystUi.ACCENT);paint.setStyle(Paint.Style.STROKE);paint.setStrokeWidth(1.25f);
            paint.setStrokeJoin(Paint.Join.ROUND);c.drawPath(trace,paint);paint.setStyle(Paint.Style.FILL);
        }
    }
    private static String time(int us) {
        return us > 0 ? String.format(Locale.ROOT, "%.1f", us / 1000.0) : "—";
    }
    private static long sLastFrames, sLastGenerated, sLastNs;
    private static boolean sWanted, detailed;
    private static int temperature = -1, battery = -1;

    private static final Runnable sTick = new Runnable() {
        @Override
        public void run() {
            if (sView == null) return;
            long frames = SettingsMenu.nativePresentedFrames();
            long generated = SettingsMenu.nativeGeneratedFrames();
            long now = SystemClock.elapsedRealtimeNanos();
            double rate = sLastNs > 0 && now > sLastNs ? (frames - sLastFrames) * 1e9 / (now - sLastNs) : 0;
            double fgRate = sLastNs > 0 && now > sLastNs ? (generated - sLastGenerated) * 1e9 / (now - sLastNs) : 0;
            String fgStatus=String.format(Locale.ROOT,"FG +%.0f",Math.max(0,fgRate));
            if (!detailed) {
                sView.compact(String.format(Locale.ROOT, "%.0f", Math.max(0,rate)),fgStatus);
                sLastGenerated = generated;
                sLastFrames = frames;
                sLastNs = now;
                sHandler.postDelayed(this, 500);
                return;
            }
            int[] data = SettingsMenu.nativeFrameSamples();
            if (now - memoryReadAt >= 5_000_000_000L || memoryReadAt == 0) {
                // /proc I/O can stall a UI frame on slow storage or under memory pressure.
                sampleMemory();
                android.content.Intent batteryInfo = sView.getContext().registerReceiver(null,
                        new android.content.IntentFilter(android.content.Intent.ACTION_BATTERY_CHANGED));
                if (batteryInfo != null) {
                    temperature = batteryInfo.getIntExtra(android.os.BatteryManager.EXTRA_TEMPERATURE, -1);
                    int level = batteryInfo.getIntExtra(android.os.BatteryManager.EXTRA_LEVEL, -1);
                    int scale = batteryInfo.getIntExtra(android.os.BatteryManager.EXTRA_SCALE, 0);
                    battery = level >= 0 && scale > 0 ? level * 100 / scale : -1;
                }
                memoryReadAt = now;
            }
            if (sLastNs != 0 && now > sLastNs && data != null) {
                double fps = (frames - sLastFrames) * 1e9 / (now - sLastNs);
                int n = data.length - 2;
                String low = "—";
                if (n >= 100) {
                    int count = (n + 99) / 100;
                    // Native history is bounded to 240 intervals, so at most three
                    // maxima are needed; retain duplicates and keep graph order.
                    int first=0,second=0,third=0;
                    for(int i=2;i<data.length;i++){
                        int v=data[i];
                        if(v>=first){third=second;second=first;first=v;}
                        else if(v>=second){third=second;second=v;}
                        else if(v>third)third=v;
                    }
                    long sum=(long)first+(count>=2?second:0)+(count>=3?third:0);
                    if(count>3){ // future larger native history: preserve exact statistic
                        int[] sorted=java.util.Arrays.copyOfRange(data,2,data.length);
                        java.util.Arrays.sort(sorted);sum=0;
                        for(int i=n-count;i<n;i++)sum+=sorted[i];
                    }
                    if (sum > 0) low = String.format(Locale.ROOT, "%.0f", count * 1e6 / sum);
                }
                String frame=n>0?time(data[data.length-1])+" ms":"—";
                String cpu=n>0?time(data[1])+" ms":"—";
                String gpu=n>0?time(data[0])+" ms":"—";
                int size = SettingsMenu.nativeOutputSize();
                String power = battery < 0 ? "—" : battery + "%";
                if (temperature >= 0) power += String.format(Locale.ROOT, " %.1f°C", temperature / 10.0);
                sView.update(String.format(Locale.ROOT,"%.0f",Math.max(0,fps)),fgStatus,low,frame,cpu,gpu,
                        memoryMb>0?memoryMb+" MiB":"—",size==0?"—":(size>>>16)+" × "+(size&65535),power,data);
            }
            sLastGenerated = generated;
            sLastFrames = frames;
            sLastNs = now;
            sHandler.postDelayed(this, 500);
        }
    };

    /** Shows (on = true) or removes the counter. */
    public static void apply(final Activity activity, final String mode) {
        activity.runOnUiThread(() -> {
            boolean on = "1".equals(mode) || "2".equals(mode);
            if (sView != null && detailed != "2".equals(mode)) remove(activity);
            detailed = "2".equals(mode);
            sWanted = on;
            if (on)
                add(activity, 0);
            else
                remove(activity);
        });
    }

    private static void add(final Activity activity, final int attempt) {
        if (sView != null || !sWanted || activity.isFinishing() || activity.isDestroyed()) return;
        final View decor = activity.getWindow().getDecorView();
        if (decor.getWindowToken() == null) {  // the game's window is not attached yet
            if (attempt < 50) sHandler.postDelayed(() -> add(activity, attempt + 1), 100);
            return;
        }
        final float dp = activity.getResources().getDisplayMetrics().density;
        Panel t = new Panel(activity,detailed);
        WindowManager.LayoutParams lp = new WindowManager.LayoutParams(
                WindowManager.LayoutParams.WRAP_CONTENT, WindowManager.LayoutParams.WRAP_CONTENT,
                WindowManager.LayoutParams.TYPE_APPLICATION_PANEL,
                WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE | WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE
                        | WindowManager.LayoutParams.FLAG_LAYOUT_IN_SCREEN | WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS,
                PixelFormat.TRANSLUCENT);
        lp.token = decor.getWindowToken();
        // Top centre, between the on-screen - and + buttons (and clear of the game's HUD).
        lp.gravity = Gravity.TOP | Gravity.CENTER_HORIZONTAL;
        lp.y = Math.round(4 * dp);
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P)
            lp.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
        try {
            activity.getWindowManager().addView(t, lp);
            SettingsMenu.nativeOverlay(detailed);
            sView = t;
            sLastNs = 0;
            sHandler.removeCallbacks(sTick);
            sHandler.post(sTick);
        } catch (Exception e) {
            android.util.Log.w("ReforgedUI", "fps counter: could not add the overlay", e);
        }
    }

    private static void remove(Activity activity) {
        sHandler.removeCallbacks(sTick);
        if (sView == null) return;
        SettingsMenu.nativeOverlay(false);
        try {
            activity.getWindowManager().removeView(sView);
        } catch (Exception e) {
            android.util.Log.w("ReforgedUI", "fps counter: could not remove the overlay", e);
        }
        sView = null;
    }
}

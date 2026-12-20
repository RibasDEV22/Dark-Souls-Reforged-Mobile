package com.dsrnative.app;

import android.animation.Animator;
import android.animation.AnimatorListenerAdapter;
import android.animation.ValueAnimator;
import android.app.Activity;
import android.app.Dialog;
import android.content.Context;
import android.graphics.*;
import android.graphics.drawable.Drawable;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.view.View;
import android.view.PixelCopy;
import android.widget.ImageView;
import android.view.Window;
import android.view.WindowManager;
import android.view.animation.DecelerateInterpolator;

/** Central UI palette and shared immutable Lite Core textures. No per-frame bitmap allocation. */
final class AmethystUi {
    static final int BASE=0xFF101014, PANEL=0xFF1A1921, CARD=0xFF282630,
            ACCENT=0xFFB18AEE, SELECTED=0xFF533781, TEXT=0xFFE7E3ED,
            DIM=0xFFB4B0BF, BORDER=0xFF443651;
    private static Bitmap dark, mask, frame;
    private AmethystUi(){}
    private static synchronized Bitmap texture(Context c,int kind) {
        Bitmap b=kind==0?dark:kind==1?mask:frame;
        if(b==null){
            int id=kind==0?R.drawable.amethyst_dark:kind==1?R.drawable.amethyst_mask:R.drawable.amethyst_frame;
            BitmapFactory.Options o=new BitmapFactory.Options();o.inScaled=false;
            b=BitmapFactory.decodeResource(c.getResources(),id,o);
            if(kind==0)dark=b;else if(kind==1)mask=b;else frame=b;
        }
        return b;
    }
    static Drawable surface(Context c,int fill,float radius,int stroke){
        boolean accent=fill==SELECTED||fill==0xFF39294F;
        return new Surface(texture(c,accent?1:0),null,fill,
                radius*c.getResources().getDisplayMetrics().density,stroke,
                c.getResources().getDisplayMetrics().density,accent);
    }
    static Drawable framed(Context c){
        float density=c.getResources().getDisplayMetrics().density;
        return new Surface(texture(c,0),texture(c,2),BASE,8*density,BORDER,density,false);
    }
    private static final class Surface extends Drawable {
        final Bitmap bitmap,frame;final int fill,stroke;final float radius,density;
        final boolean accent;final Paint paint=new Paint(Paint.ANTI_ALIAS_FLAG|Paint.FILTER_BITMAP_FLAG);
        final RectF bounds=new RectF(),dest=new RectF();final Rect src=new Rect();
        final Path clip=new Path();
        final BitmapShader grain;
        private Bitmap cachedFrame;
        private boolean frameAttempted;
        private final Paint cachedPaint=new Paint(Paint.FILTER_BITMAP_FLAG);
        final Matrix grainMatrix=new Matrix();
        final RectF tile=new RectF();
        final ColorFilter tint=new PorterDuffColorFilter(0xFF9C70E4,PorterDuff.Mode.MULTIPLY);
        Surface(Bitmap bitmap,Bitmap frame,int fill,float radius,int stroke,float density,boolean accent){
            this.bitmap=bitmap;this.frame=frame;this.fill=fill;this.radius=radius;this.stroke=stroke;this.density=density;this.accent=accent;
            grain=bitmap==null?null:new BitmapShader(bitmap,Shader.TileMode.MIRROR,Shader.TileMode.MIRROR);
        }
        @Override protected void onBoundsChange(Rect b){
            cachedFrame=null;frameAttempted=false;
            bounds.set(b);clip.reset();
            if(frame!=null)clip.addRoundRect(bounds,radius,radius,Path.Direction.CW);
            if(grain!=null){
                // Same scale on X and Y. Large surfaces repeat instead of stretching;
                // small controls show a crop of the same grain, independent of aspect ratio.
                float tileDp=accent?112f:184f;
                float scale=tileDp*density/Math.max(1,Math.min(bitmap.getWidth(),bitmap.getHeight()));
                grainMatrix.setScale(scale,scale);
                grainMatrix.postTranslate(bounds.centerX()-bitmap.getWidth()*scale*.5f,
                        bounds.centerY()-bitmap.getHeight()*scale*.5f);
                grain.setLocalMatrix(grainMatrix);
            }
        }
        @Override public void draw(Canvas c){
            if(bounds.isEmpty())return;
            // The ornate nine-slice frame is static. Rasterize it once per size instead
            // of replaying dozens of clipped bitmap draws on every software scroll.
            if(frame!=null){
                if(!frameAttempted){
                    frameAttempted=true;
                    int w=getBounds().width(),h=getBounds().height();
                    if(w>0&&h>0&&(long)w*h<=3_000_000L){
                        try{
                            Bitmap image=Bitmap.createBitmap(w,h,Bitmap.Config.ARGB_8888);
                            Canvas cached=new Canvas(image);
                            cached.translate(-bounds.left,-bounds.top);
                            drawSurface(cached);
                            cachedFrame=image;
                        }catch(OutOfMemoryError ignored){ /* direct draw fallback */ }
                    }
                }
                if(cachedFrame!=null){c.drawBitmap(cachedFrame,null,bounds,cachedPaint);return;}
            }
            drawSurface(c);
        }
        private void drawSurface(Canvas c){
            paint.setStyle(Paint.Style.FILL);paint.setColor(fill);paint.setColorFilter(null);
            c.drawRoundRect(bounds,radius,radius,paint);
            if(grain!=null){
                paint.setColor(Color.WHITE);
                paint.setAlpha(accent?34:68);
                paint.setColorFilter(accent?tint:null);
                paint.setShader(grain);
                c.drawRoundRect(bounds,radius,radius,paint);
                paint.setShader(null);paint.setColorFilter(null);paint.setAlpha(255);
            }
            if(frame!=null){
                int save=c.save();c.clipPath(clip);
                int w=frame.getWidth(),h=frame.getHeight(), edge=Math.min(w,h)/6;
                float corner=Math.min(22*density,Math.min(bounds.width(),bounds.height())*.25f);
                paint.setAlpha(145);
                for(int y=0;y<3;y++)for(int x=0;x<3;x++){
                    if(x==1&&y==1)continue;
                    src.set(x==0?0:x==1?edge:w-edge,y==0?0:y==1?edge:h-edge,
                            x==0?edge:x==1?w-edge:w,y==0?edge:y==1?h-edge:h);
                    dest.set(x==0?bounds.left:x==1?bounds.left+corner:bounds.right-corner,
                            y==0?bounds.top:y==1?bounds.top+corner:bounds.bottom-corner,
                            x==0?bounds.left+corner:x==1?bounds.right-corner:bounds.right,
                            y==0?bounds.top+corner:y==1?bounds.bottom-corner:bounds.bottom);
                    if(x!=1&&y!=1)c.drawBitmap(frame,src,dest,paint);
                    else drawEdge(c,x==1,corner/edge);
                }
                paint.setAlpha(255);
                c.restoreToCount(save);
            }
            if(stroke!=0){
                paint.setColor(stroke);paint.setStyle(Paint.Style.STROKE);paint.setStrokeWidth(Math.max(1,density));
                c.drawRoundRect(bounds,radius,radius,paint);paint.setStyle(Paint.Style.FILL);
            }
        }
        /** Repeat straight nine-slice edges at the same scale as the corners.
         * Clip the final tile; mirror alternate tiles to avoid a stretched seam. */
        private void drawEdge(Canvas c,boolean horizontal,float scale){
            if(dest.isEmpty()||scale<=0)return;
            float step=(horizontal?src.width():src.height())*scale;
            if(step<1)return;
            float start=horizontal?dest.left:dest.top, end=horizontal?dest.right:dest.bottom;
            int clipped=c.save();
            c.clipRect(dest);
            for(int i=0;start+i*step<end;i++){
                float pos=start+i*step;
                if(horizontal)tile.set(pos,dest.top,pos+step,dest.bottom);
                else tile.set(dest.left,pos,dest.right,pos+step);
                int saved=c.save();
                if((i&1)!=0)c.scale(horizontal?-1:1,horizontal?1:-1,tile.centerX(),tile.centerY());
                c.drawBitmap(frame,src,tile,paint);
                c.restoreToCount(saved);
            }
            c.restoreToCount(clipped);
        }
        @Override public void setAlpha(int a){}
        @Override public void setColorFilter(ColorFilter f){}
        @Override public int getOpacity(){return PixelFormat.TRANSLUCENT;}
    }
    static boolean blurEnabled(Context c){return c.getSharedPreferences("reforged_ui",0).getBoolean("menu_blur",true);}
    static void setBlurEnabled(Context c,boolean v){c.getSharedPreferences("reforged_ui",0).edit().putBoolean("menu_blur",v).apply();}

    /** The Vulkan final-frame DOF covers live menus. A hard pause stops Vulkan
     * before it can draw again; capture the paused window once at low resolution
     * and display it below the dialog, independently of compositor blur support. */
    static final class Backdrop {
        private final Activity activity;private final Dialog dialog;
        private ValueAnimator animator;private float progress;private boolean closing,disposed;
        private ImageView frozenLayer;
        private boolean capturePending, captureAttempted, frozenReady;
        private int captureGeneration;
        private void attachFrozenLayer(){
            if(Build.VERSION.SDK_INT<26)return;
            View decor=activity.getWindow().getDecorView();
            if(decor.getWindowToken()==null)return;
            ImageView layer=new ImageView(activity);
            layer.setScaleType(ImageView.ScaleType.FIT_XY);
            layer.setAlpha(0f);
            layer.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO);
            WindowManager.LayoutParams lp=new WindowManager.LayoutParams(-1,-1,
                    WindowManager.LayoutParams.TYPE_APPLICATION_PANEL,
                    WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE|WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE|
                    WindowManager.LayoutParams.FLAG_LAYOUT_IN_SCREEN|WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS,
                    PixelFormat.TRANSLUCENT);
            lp.token=decor.getWindowToken();
            if(Build.VERSION.SDK_INT>=28)
                lp.layoutInDisplayCutoutMode=WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            try{activity.getWindowManager().addView(layer,lp);frozenLayer=layer;}
            catch(RuntimeException ignored){}
        }
        private void invalidateFrozen(){
            if(capturePending||captureAttempted||frozenReady){
                captureGeneration++;capturePending=false;captureAttempted=false;frozenReady=false;
                if(frozenLayer!=null){frozenLayer.setAlpha(0f);frozenLayer.setImageDrawable(null);}
            }
        }
        private void updateFrozen(){
            if(frozenLayer==null||disposed||closing)return;
            if(!blurEnabled(activity)||!SettingsMenu.menuSimulationHeld()){invalidateFrozen();return;}
            if(captureAttempted)return;
            View decor=activity.getWindow().getDecorView();
            if(decor.getWidth()<=0||decor.getHeight()<=0)return;
            // A fraction of the original pixels; one capture per paused state.
            final Bitmap frame=Bitmap.createBitmap(Math.max(1,decor.getWidth()/20),
                    Math.max(1,decor.getHeight()/20),Bitmap.Config.ARGB_8888);
            int generation=++captureGeneration;
            captureAttempted=true;capturePending=true;
            try{
                PixelCopy.request(activity.getWindow(),frame,result->{
                    if(disposed||closing||generation!=captureGeneration||frozenLayer==null||
                       !blurEnabled(activity)||!SettingsMenu.menuSimulationHeld())return;
                    capturePending=false;
                    if(result!=PixelCopy.SUCCESS)return;
                    // 3x3 low-resolution optical gather, then filtered enlargement.
                    int w=frame.getWidth(),h=frame.getHeight();
                    int[] src=new int[w*h],dst=new int[w*h];
                    frame.getPixels(src,0,w,0,0,w,h);
                    for(int y=0;y<h;y++)for(int x=0;x<w;x++){
                        int r=0,g=0,b=0;
                        for(int dy=-1;dy<=1;dy++)for(int dx=-1;dx<=1;dx++){
                            int c=src[Math.max(0,Math.min(h-1,y+dy))*w+Math.max(0,Math.min(w-1,x+dx))];
                            r+=Color.red(c);g+=Color.green(c);b+=Color.blue(c);
                        }
                        dst[y*w+x]=Color.rgb(r/9,g/9,b/9);
                    }
                    frame.setPixels(dst,0,w,0,0,w,h);
                    android.graphics.drawable.BitmapDrawable drawable=
                        new android.graphics.drawable.BitmapDrawable(activity.getResources(),frame);
                    drawable.setFilterBitmap(true);
                    frozenLayer.setImageDrawable(drawable);frozenReady=true;apply(progress);
                },new Handler(Looper.getMainLooper()));
            }catch(RuntimeException ignored){capturePending=false;}
        }
        Backdrop(Activity a,Dialog d,View v){activity=a;dialog=d;
            attachFrozenLayer(); // attach below the dialog before it is shown
            Window w=d.getWindow();if(w!=null){w.addFlags(WindowManager.LayoutParams.FLAG_DIM_BEHIND);w.setDimAmount(0);}
            // Fade the composited window instead of alpha-blending the entire software view tree.
            if(w!=null){WindowManager.LayoutParams lp=w.getAttributes();lp.alpha=0;w.setAttributes(lp);}
        }
        private void apply(float f){
            progress=f;
            Window w=dialog.getWindow();if(w==null)return;
            WindowManager.LayoutParams lp=w.getAttributes();
            lp.alpha=f;
            lp.dimAmount=.40f*f;
            if(frozenLayer!=null)frozenLayer.setAlpha(frozenReady?f:0f);
            if(Build.VERSION.SDK_INT>=31){
                WindowManager wm=activity.getSystemService(WindowManager.class);
                boolean enabled=!frozenReady&&blurEnabled(activity)&&wm!=null&&wm.isCrossWindowBlurEnabled();
                if(enabled)lp.flags|=WindowManager.LayoutParams.FLAG_BLUR_BEHIND;
                else lp.flags&=~WindowManager.LayoutParams.FLAG_BLUR_BEHIND;
                // Use a few discrete blur steps; changing the kernel every frame is expensive.
                int max=Math.round(Math.min(120,48*activity.getResources().getDisplayMetrics().density));
                int radius=f>=1f?max:Math.min(max,Math.round(max*f/8f)*8);
                lp.setBlurBehindRadius(enabled?radius:0);
            }
            w.setAttributes(lp);
        }
        private void animate(float target,long duration,Runnable end){
            if(animator!=null){animator.removeAllListeners();animator.cancel();}
            animator=ValueAnimator.ofFloat(progress,target);animator.setDuration(duration);
            animator.setInterpolator(new DecelerateInterpolator());
            animator.addUpdateListener(a->{if(!disposed)apply((Float)a.getAnimatedValue());});
            animator.addListener(new AnimatorListenerAdapter(){
                @Override public void onAnimationEnd(Animator a){if(!disposed&&end!=null)end.run();}
            });
            animator.start();
        }
        void open(){if(!disposed){updateFrozen();apply(0);animate(1,220,null);}}
        void refresh(){if(!disposed&&!closing){updateFrozen();apply(progress);}}
        void close(){if(disposed||closing)return;closing=true;animate(0,180,dialog::dismiss);}
        void dispose(){
            disposed=true;invalidateFrozen();
            if(animator!=null){animator.removeAllListeners();animator.cancel();animator=null;}
            if(frozenLayer!=null){
                try{activity.getWindowManager().removeViewImmediate(frozenLayer);}catch(RuntimeException ignored){}
                frozenLayer=null;
            }
        }
    }
}

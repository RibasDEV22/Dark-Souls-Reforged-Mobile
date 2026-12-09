package com.dsrnative.app;

import android.graphics.*;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.text.InputFilter;
import android.text.TextUtils;
import android.view.Gravity;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowManager;
import android.widget.*;
import java.util.ArrayDeque;
import java.util.Random;

/** Android-only cinematic achievement renderer and developer preview. No guest/JNI,
 * multiplayer, achievement persistence, network or engine calls. */
final class AchievementBanner {
    enum Fx {
        EMBER(0xffe9a15f, 3, 1.5f), DIVINE(0xffe8ce8a, 5, 3),
        SORCERY(0xff80bcf4, 4, 2), ABYSS(0xffad89df, 4, 2),
        FROST(0xffb2dce7, 4, 2), STEEL(0xffc1c5c9, 4, 2),
        NATURE(0xffa7be87, 3, 1.5f), PLATINUM(0xffd4c5ff, 7, 4);
        final int tint; final float hold, tail;
        Fx(int tint,float hold,float tail){this.tint=tint;this.hold=hold;this.tail=tail;}
    }
    enum Glyph { FLAME, CUP, BOOK, CROWN, DIAMOND, MOON, SUN, ORBIT, SHIELD, LEAF, BELL, STAR }
    enum Anchor { TOP_RIGHT, TOP_CENTER, TOP_LEFT, CENTER, BOTTOM_CENTER }
    enum Motion { CINEMATIC, SOFT, REDUCED }
    enum Tier { BRONZE, SILVER, GOLD, PLATINUM }
    static final class Spec {
        String heading="ACHIEVEMENT UNLOCKED", title="Enkindle", description="Light your first bonfire.";
        String fxLabel="EMBER";
        Fx fx=Fx.EMBER; Glyph icon=Glyph.FLAME, seal=Glyph.STAR;
        Tier tier=Tier.BRONZE; Anchor anchor=Anchor.TOP_RIGHT; Motion motion=Motion.CINEMATIC;
        int color=Fx.EMBER.tint, particles=40;
        float hold=3, tail=1.5f, intensity=.85f, scale=.90f, opacity=.94f, speed=1, iconScale=1;
        boolean border=true, ornament=true, showIcon=true, showSeal=true, showFxLabel=false;
        Bitmap artwork, sealArtwork; // optional caller-owned bitmaps; never recycled by renderer
        Spec copy(){
            Spec s=new Spec();s.heading=heading;s.title=title;s.description=description;s.fxLabel=fxLabel;
            s.fx=fx;s.icon=icon;s.seal=seal;s.tier=tier;s.anchor=anchor;s.motion=motion;s.color=color;
            s.particles=particles;s.hold=hold;s.tail=tail;s.intensity=intensity;s.scale=scale;
            s.opacity=opacity;s.speed=speed;s.iconScale=iconScale;s.border=border;s.ornament=ornament;
            s.showIcon=showIcon;s.showSeal=showSeal;s.showFxLabel=showFxLabel;s.artwork=artwork;s.sealArtwork=sealArtwork;
            return s;
        }
        Spec normalized(){
            Spec s=copy();s.heading=trim(s.heading,64);s.title=trim(s.title,100);
            s.description=trim(s.description,220);s.fxLabel=trim(s.fxLabel,24);
            s.hold=clamp(s.hold,1,15);s.tail=clamp(s.tail,0,8);s.intensity=clamp(s.intensity,0,1);
            s.scale=clamp(s.scale,.65f,1.25f);s.opacity=clamp(s.opacity,.45f,1);
            s.speed=clamp(s.speed,.35f,2);s.iconScale=clamp(s.iconScale,.7f,1.2f);
            s.particles=Math.max(0,Math.min(120,s.particles));s.color|=0xff000000;
            if(s.motion==Motion.REDUCED){s.particles=0;s.tail=0;}
            return s;
        }
    }
    private static final String[] NAMES={"Enkindle","Lordvessel","Wisdom of a Sage","Darkwraith","The Dark Soul","Custom"};
    private static Spec preset(int i){
        Spec s=new Spec();
        switch(i){
            case 1:s.title=NAMES[i];s.description="Obtain the vessel of the lords.";s.fx=Fx.DIVINE;s.icon=Glyph.CUP;s.seal=Glyph.SUN;s.tier=Tier.GOLD;break;
            case 2:s.title=NAMES[i];s.description="Complete the sorcery collection.";s.fx=Fx.SORCERY;s.icon=Glyph.BOOK;s.seal=Glyph.ORBIT;s.tier=Tier.SILVER;break;
            case 3:s.title=NAMES[i];s.description="Discover the covenant of the abyss.";s.fx=Fx.ABYSS;s.icon=Glyph.MOON;s.seal=Glyph.DIAMOND;s.tier=Tier.SILVER;break;
            case 4:s.title=NAMES[i];s.description="Complete all other achievements.";s.fx=Fx.PLATINUM;s.icon=Glyph.DIAMOND;s.seal=Glyph.CROWN;s.tier=Tier.PLATINUM;s.particles=76;break;
            default:break;
        }
        s.color=s.fx.tint;s.fxLabel=s.fx.name();s.hold=s.fx.hold;s.tail=s.fx.tail;return s;
    }
    private static final float ART_SCALE = .70f; // 30% reduction in linear dimensions, independent of Studio scale
    private final GameActivity activity;
    private final Handler ui=new Handler(Looper.getMainLooper());
    private final ArrayDeque<Spec> queue=new ArrayDeque<>();
    private EnhancedDialog editor;
    private Scene scene;
    private Spec draft=new Spec();
    private int generation;
    private boolean pending;
    AchievementBanner(GameActivity activity){this.activity=activity;}
    private boolean allowed(){return activity.developerActive()&&!activity.isFinishing()&&!activity.isDestroyed();}
    private int dp(float n){return EnhancedDialog.dp(activity,n);}
    private static String trim(String s,int n){if(s==null)return "";s=s.replace('\n',' ').trim();return s.length()>n?s.substring(0,n):s;}
    private static float clamp(float v,float lo,float hi){return Float.isNaN(v)?lo:Math.max(lo,Math.min(hi,v));}
    private static float ease(float v){v=clamp(v,0,1);return v*v*(3-2*v);}
    private static int alpha(int c,float a){return (c&0xffffff)|((int)(255*clamp(a,0,1))<<24);}
    // Main-thread preview API. Queue is bounded, snapshots prevent editor mutation during playback.
    void enqueue(Spec spec){
        if(!allowed()||spec==null)return;
        if(queue.size()>=8)queue.removeFirst();
        queue.addLast(spec.normalized());if(scene==null&&!pending)next();
    }
    void preview(Spec spec){clearPlayback();enqueue(spec);}
    private void next(){
        if(!allowed()){clearPlayback();return;}
        Spec s=queue.pollFirst();if(s==null)return;
        final int token=generation;pending=true;
        ui.postDelayed(new Runnable(){
            int attempts=24;
            @Override public void run(){
                if(token!=generation)return;
                if(!allowed()){clearPlayback();return;}
                View d=activity.getWindow().getDecorView();
                if(!activity.hasWindowFocus()||d.getWindowToken()==null||d.getWidth()==0||d.getHeight()==0){
                    if(--attempts>0)ui.postDelayed(this,100);else{pending=false;next();}return;
                }
                pending=false;attach(d,s,token);
            }
        },250);
    }
    private void attach(View d,Spec s,int token){
        int left=0,right=0,top=0,bottom=0;
        WindowInsets in=d.getRootWindowInsets();
        if(in!=null&&in.getDisplayCutout()!=null){
            left=in.getDisplayCutout().getSafeInsetLeft();right=in.getDisplayCutout().getSafeInsetRight();
            top=in.getDisplayCutout().getSafeInsetTop();bottom=in.getDisplayCutout().getSafeInsetBottom();
        }
        int aw=Math.max(1,d.getWidth()-left-right),ah=Math.max(1,d.getHeight()-top-bottom);
        int width=Math.max(1,Math.min(aw-dp(12),Math.min(dp(480*s.scale),Math.round(aw*.57f*s.scale))));
        if(aw<dp(500))width=Math.max(1,Math.min(aw-dp(12),dp(400*s.scale)));
        int height=Math.max(1,Math.min(ah-dp(8),Math.round(width*220f/540f)));
        width=Math.max(1,Math.round(width*ART_SCALE));
        height=Math.max(1,Math.round(height*ART_SCALE));
        WindowManager.LayoutParams lp=new WindowManager.LayoutParams(width,height,WindowManager.LayoutParams.TYPE_APPLICATION_PANEL,
            WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE|WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE,
            PixelFormat.TRANSLUCENT);
        lp.token=d.getWindowToken();
        switch(s.anchor){
            case TOP_LEFT:lp.gravity=Gravity.TOP|Gravity.LEFT;lp.x=left+dp(6);lp.y=top+dp(6);break;
            case TOP_CENTER:lp.gravity=Gravity.TOP|Gravity.CENTER_HORIZONTAL;lp.x=(left-right)/2;lp.y=top+dp(6);break;
            case CENTER:lp.gravity=Gravity.CENTER;lp.x=(left-right)/2;lp.y=(top-bottom)/2;break;
            case BOTTOM_CENTER:lp.gravity=Gravity.BOTTOM|Gravity.CENTER_HORIZONTAL;lp.x=(left-right)/2;lp.y=bottom+dp(6);break;
            default:lp.gravity=Gravity.TOP|Gravity.RIGHT;lp.x=right+dp(6);lp.y=top+dp(6);break;
        }
        Scene v=new Scene(s,()->{
            if(token!=generation)return;
            detach();next();
        });
        v.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO_HIDE_DESCENDANTS);
        try{activity.getWindowManager().addView(v,lp);scene=v;}
        catch(RuntimeException e){android.util.Log.w("DSRNative","Achievement preview unavailable",e);next();}
    }
    private void detach(){
        Scene old=scene;scene=null;
        if(old!=null){old.stop();try{activity.getWindowManager().removeViewImmediate(old);}catch(RuntimeException ignored){}}
    }
    void clearPlayback(){generation++;pending=false;ui.removeCallbacksAndMessages(null);queue.clear();detach();}
    void clear(){clearPlayback();if(editor!=null)editor.dismiss();}
    private EditText field(LinearLayout body,String label,String value,int max){
        caption(body,label);EditText e=new EditText(activity);e.setSingleLine(true);
        e.setFilters(new InputFilter[]{new InputFilter.LengthFilter(max)});e.setText(value);
        EnhancedDialog.styleField(e);body.addView(e);return e;
    }
    private void caption(LinearLayout body,String text){
        TextView v=EnhancedDialog.text(activity,text,12,0xffb7a17d);v.setPadding(0,dp(10),0,dp(4));body.addView(v);
    }
    private interface Change {void set(int value);}
    private void slider(LinearLayout body,String name,int min,int max,int current,Change fn){
        TextView label=EnhancedDialog.text(activity,name+" · "+current,12,0xffe5d6b7);body.addView(label);
        SeekBar bar=new SeekBar(activity);bar.setMax(max-min);bar.setProgress(current-min);body.addView(bar);
        bar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener(){
            public void onProgressChanged(SeekBar b,int p,boolean user){label.setText(name+" · "+(min+p));fn.set(min+p);}
            public void onStartTrackingTouch(SeekBar b){} public void onStopTrackingTouch(SeekBar b){}
        });
    }
    private void cycle(LinearLayout body,String title,String[] values,int current,Change fn){
        final int[] index={current};TextView v=EnhancedDialog.action(activity,title+" · "+values[current],false);
        v.setOnClickListener(w->{index[0]=(index[0]+1)%values.length;v.setText(title+" · "+values[index[0]]);fn.set(index[0]);});body.addView(v);
    }
    private void toggle(LinearLayout body,String label,boolean checked,Change fn){
        Switch b=new Switch(activity);b.setText(label);b.setTextColor(0xffe0d2b4);b.setChecked(checked);
        b.setOnCheckedChangeListener((v,on)->fn.set(on?1:0));body.addView(b);
    }
    private static String[] names(Enum<?>[] values){String[] out=new String[values.length];for(int i=0;i<values.length;i++)out[i]=values[i].name();return out;}
    void open(){
        if(!allowed()||editor!=null)return;clearPlayback();
        final Spec s=draft.copy();
        LinearLayout body=new LinearLayout(activity);body.setOrientation(LinearLayout.VERTICAL);
        body.addView(EnhancedDialog.text(activity,"REFORGED / CHRONICLE OF DEEDS · Local visual preview only",12,0xffcbb184));
        caption(body,"PRESETS");
        for(int i=0;i<5;i++){final int index=i;TextView v=EnhancedDialog.action(activity,NAMES[i],false);
            v.setOnClickListener(w->{EnhancedDialog old=editor;draft=preset(index);editor=null;if(old!=null){old.setOnDismissListener(null);old.dismiss();}ui.post(this::open);});body.addView(v);}
        EditText heading=field(body,"Heading",s.heading,64),title=field(body,"Achievement",s.title,100),
            description=field(body,"Description",s.description,220),fxLabel=field(body,"FX label",s.fxLabel,24),
            color=field(body,"Accent · #RRGGBB (blank = FX default)",String.format(java.util.Locale.ROOT,"#%06X",s.color&0xffffff),7);
        caption(body,"ART DIRECTION");
        cycle(body,"FX",names(Fx.values()),s.fx.ordinal(),i->{s.fx=Fx.values()[i];color.setText(String.format(java.util.Locale.ROOT,"#%06X",s.fx.tint&0xffffff));fxLabel.setText(s.fx.name());});
        cycle(body,"Achievement icon",names(Glyph.values()),s.icon.ordinal(),i->s.icon=Glyph.values()[i]);
        cycle(body,"FX seal",names(Glyph.values()),s.seal.ordinal(),i->s.seal=Glyph.values()[i]);
        cycle(body,"Tier",names(Tier.values()),s.tier.ordinal(),i->s.tier=Tier.values()[i]);
        cycle(body,"Position",names(Anchor.values()),s.anchor.ordinal(),i->s.anchor=Anchor.values()[i]);
        cycle(body,"Motion",names(Motion.values()),s.motion.ordinal(),i->s.motion=Motion.values()[i]);
        slider(body,"Visible time (0.1s)",10,150,Math.round(s.hold*10),i->s.hold=i/10f);
        slider(body,"Residual FX (0.1s)",0,80,Math.round(s.tail*10),i->s.tail=i/10f);
        slider(body,"Particle budget",0,120,s.particles,i->s.particles=i);
        slider(body,"FX intensity (%)",0,100,Math.round(s.intensity*100),i->s.intensity=i/100f);
        slider(body,"FX speed (%)",35,200,Math.round(s.speed*100),i->s.speed=i/100f);
        slider(body,"Banner scale (%)",65,125,Math.round(s.scale*100),i->s.scale=i/100f);
        slider(body,"Icon scale (%)",70,120,Math.round(s.iconScale*100),i->s.iconScale=i/100f);
        slider(body,"Plate opacity (%)",45,100,Math.round(s.opacity*100),i->s.opacity=i/100f);
        toggle(body,"Forged frame",s.border,i->s.border=i!=0);
        toggle(body,"Ornamental divider",s.ornament,i->s.ornament=i!=0);
        toggle(body,"Achievement icon",s.showIcon,i->s.showIcon=i!=0);
        toggle(body,"FX seal",s.showSeal,i->s.showSeal=i!=0);
        toggle(body,"Inscription",s.showFxLabel,i->s.showFxLabel=i!=0);
        editor=new EnhancedDialog.Builder(activity).setTitle("Chronicle of Deeds · Reforged").setView(body)
            .setNegativeButton("Close",null).setNeutralButton("Clear",(d,w)->clearPlayback())
            .setPositiveButton("Preview in game",(d,w)->{
                if(!allowed())return;
                s.heading=heading.getText().toString();s.title=title.getText().toString();s.description=description.getText().toString();s.fxLabel=fxLabel.getText().toString();
                try{s.color=Color.parseColor(color.getText().toString().trim());}catch(IllegalArgumentException ex){s.color=s.fx.tint;}
                draft=s.normalized();preview(draft);
            }).create();
        final EnhancedDialog opened=editor;
        editor.setOnDismissListener(d->{if(editor==opened)editor=null;});GameActivity.showImmersive(editor);
    }
    private static final Typeface SERIF=Typeface.create("serif",Typeface.BOLD), SANS=Typeface.create("serif",Typeface.NORMAL);
    private final class Scene extends View {
        final Spec s;final Runnable done;final Paint p=new Paint(Paint.ANTI_ALIAS_FLAG|Paint.FILTER_BITMAP_FLAG);
        final Path path=new Path(), trace=new Path();
        final PathMeasure frameLeft=new PathMeasure(), frameRight=new PathMeasure();
        final RectF box=new RectF(21,32,519,162), imageRect=new RectF();
        final LinearGradient plate,rail,metal;final RadialGradient glow;
        final Path plateShape=new Path(), grain=new Path(), scars=new Path(), filigree=new Path(), crest=new Path(), scratches=new Path();
        final float[] seedX,seedY,phase,size,drift;
        final String title,description,heading,caption;
        final float in,out,visible,end;long start=-1;boolean stopped;
        Scene(Spec s,Runnable done){
            super(activity);this.s=s;this.done=done;
            in=s.motion==Motion.REDUCED?.18f:s.motion==Motion.SOFT?.36f:1.15f;
            // Two mirrored paths meet at the bottom center; measured once, reused every frame.
            frameLeft.setPath(frameHalf(false),false);
            frameRight.setPath(frameHalf(true),false);
            out=s.motion==Motion.REDUCED?.18f:s.motion==Motion.SOFT?.4f:.82f;
            visible=in+s.hold+out;end=visible+s.tail;
            plate=new LinearGradient(0,32,0,162,new int[]{0xff32291d,0xff17130e,0xff0e0d0b,0xff242015},new float[]{0,.17f,.77f,1},Shader.TileMode.CLAMP);
            rail=new LinearGradient(125,0,480,0,new int[]{alpha(s.color,0),alpha(s.color,.75f),alpha(s.color,0)},null,Shader.TileMode.CLAMP);
            metal=new LinearGradient(0,32,0,162,new int[]{0xffe4c58a,0xff6b4929,0xff9b7748,0xff3b2a18,0xffb58c54},new float[]{0,.25f,.48f,.8f,1},Shader.TileMode.CLAMP);
            buildArt();
            glow=new RadialGradient(0,0,1,new int[]{alpha(s.color,.40f),alpha(s.color,.12f),alpha(s.color,0)},null,Shader.TileMode.CLAMP);
            int n=s.particles;seedX=new float[n];seedY=new float[n];phase=new float[n];size=new float[n];drift=new float[n];
            Random rng=new Random(0x52464f52L+s.fx.ordinal()*917L);
            for(int i=0;i<n;i++){seedX[i]=rng.nextFloat();seedY[i]=rng.nextFloat();phase[i]=rng.nextFloat();size[i]=rng.nextFloat();drift[i]=rng.nextFloat()*2-1;}
            float room=519-(s.showSeal?95:26)-(s.showIcon?135:40);
            title=fit(s.title,27,SERIF,room);description=fit(s.description,17,SANS,room);
            heading=fit(s.heading,14,SERIF,room);caption=fit(s.fxLabel,12,SANS,76);
        }
        void buildArt(){
            plateShape.moveTo(35,32);plateShape.lineTo(505,32);plateShape.lineTo(519,46);
            plateShape.lineTo(519,148);plateShape.lineTo(505,162);plateShape.lineTo(35,162);
            plateShape.lineTo(21,148);plateShape.lineTo(21,46);plateShape.close();
            Random texture=new Random(0x534f554cL);
            for(int i=0;i<420;i++){
                float x=22+texture.nextFloat()*496,y=33+texture.nextFloat()*128;
                grain.moveTo(x,y);grain.lineTo(x+.6f+texture.nextFloat()*2.4f,y+.15f);
            }
            for(int i=0;i<34;i++){
                float x=26+texture.nextFloat()*488,y=35+texture.nextFloat()*123;
                scars.moveTo(x,y);scars.rLineTo(3+texture.nextFloat()*12,-.5f-texture.nextFloat()*2);
            }
            for(int i=0;i<22;i++){
                float x=36+texture.nextFloat()*468,y=i%2==0?34:160;
                scratches.moveTo(x,y);scratches.rLineTo(1+texture.nextFloat()*4,i%2==0?2:-2);
            }
            // Reusable engraved corner vine, reflected into the other three corners.
            filigree.moveTo(0,27);filigree.cubicTo(0,6,15,0,35,0);
            filigree.moveTo(4,19);filigree.cubicTo(14,21,22,4,30,7);
            filigree.moveTo(10,12);filigree.cubicTo(4,3,19,2,20,10);
            filigree.moveTo(18,7);filigree.quadTo(26,15,34,5);
            crest.moveTo(0,-43);crest.cubicTo(14,-35,27,-36,38,-34);crest.lineTo(35,7);
            crest.cubicTo(30,27,13,36,0,43);crest.cubicTo(-13,36,-30,27,-35,7);
            crest.lineTo(-38,-34);crest.cubicTo(-27,-36,-14,-35,0,-43);crest.close();
        }
        Path frameHalf(boolean right){
            Path f=new Path();
            float edge=right?519:21,inner=right?505:35;
            f.moveTo(270,32);f.lineTo(inner,32);f.lineTo(edge,46);
            f.lineTo(edge,148);f.lineTo(inner,162);f.lineTo(270,162);
            return f;
        }
        float stage(float t,float begin,float finish){
            return s.motion==Motion.CINEMATIC?ease((t/in-begin)/(finish-begin)):1f;
        }
        void traceFrame(Canvas c,PathMeasure measure,float progress){
            trace.reset();
            if(measure.getSegment(0,measure.getLength()*progress,trace,true))c.drawPath(trace,p);
        }
        String fit(String value,float px,Typeface face,float width){
            android.text.TextPaint tp=new android.text.TextPaint(Paint.ANTI_ALIAS_FLAG);
            tp.setTypeface(face);tp.setTextSize(px);return TextUtils.ellipsize(value,tp,width,TextUtils.TruncateAt.END).toString();
        }
        void stop(){stopped=true;}
        @Override protected void onDetachedFromWindow(){stop();super.onDetachedFromWindow();}
        @Override protected void onDraw(Canvas c){
            super.onDraw(c);if(stopped)return;
            if(!allowed()||!activity.hasWindowFocus()){stopped=true;post(done);return;}
            long now=SystemClock.uptimeMillis();if(start<0)start=now;
            float t=(now-start)/1000f;if(t>=end){stopped=true;post(done);return;}
            float k=Math.min(getWidth()/540f,getHeight()/220f);
            c.save();c.translate((getWidth()-540*k)/2,(getHeight()-220*k)/2);c.scale(k,k);
            float a=t<in?ease(t/in):t<in+s.hold?1:1-ease((t-in-s.hold)/out);
            if(a>0){
                c.save();
                panel(c,t,a);c.restore();
            }
            if(s.motion!=Motion.REDUCED&&s.intensity>0)particles(c,t);
            c.restore();
            if(s.motion==Motion.REDUCED&&t>=in&&t<in+s.hold)postInvalidateDelayed(Math.max(1,(long)((in+s.hold-t)*1000)));
            else postInvalidateOnAnimation();
        }
        void fill(int col,float a){p.setShader(null);p.setStyle(Paint.Style.FILL);p.setColor(alpha(col,a));}
        void stroke(int col,float a,float w){fill(col,a);p.setStyle(Paint.Style.STROKE);p.setStrokeWidth(w);p.setStrokeJoin(Paint.Join.ROUND);p.setStrokeCap(Paint.Cap.ROUND);}
        void halo(Canvas c,float x,float y,float r,float a){
            if(a<=0||r<=0)return;c.save();c.translate(x,y);c.scale(r,r);p.setStyle(Paint.Style.FILL);p.setShader(glow);p.setAlpha((int)(255*clamp(a,0,1)));c.drawCircle(0,0,1,p);p.setShader(null);c.restore();
        }
        void diamond(Canvas c,float x,float y,float r,int col,float a){fill(col,a);path.reset();path.moveTo(x,y-r);path.lineTo(x+r,y);path.lineTo(x,y+r);path.lineTo(x-r,y);path.close();c.drawPath(path,p);}
        void text(Canvas c,String v,float x,float y,float px,Typeface f,int color,float a,boolean centered){
            fill(color,a);p.setTypeface(f);p.setTextSize(px);p.setTextAlign(centered?Paint.Align.CENTER:Paint.Align.LEFT);c.drawText(v,x,y,p);
        }
        void panel(Canvas c,float t,float a){
            final boolean cinematic=s.motion==Motion.CINEMATIC;
            float reveal=stage(t,.05f,.65f), edge=stage(t,.18f,.83f);
            float iconA=a*stage(t,.10f,.65f), textA=a*stage(t,.32f,.86f);
            float sealA=a*stage(t,.48f,.92f), railA=a*stage(t,.54f,.97f);
            float dying=t>in+s.hold?ease((t-in-s.hold)/out):0;
            if(cinematic&&t<in&&s.intensity>0){
                float spark=stage(t,0,.18f)*(1-stage(t,.28f,.72f));
                halo(c,78,96,48+reveal*32,spark*s.intensity);
                fill(0xffe9c48a,spark);c.drawCircle(78,96,2+spark*3,p);
            }
            c.save();
            if(cinematic)c.translate(0,8*(1-reveal)-6*dying);
            fill(Color.BLACK,.45f*a);c.save();c.translate(0,4);c.drawPath(plateShape,p);c.restore();
            p.setShader(plate);p.setStyle(Paint.Style.FILL);p.setAlpha((int)(255*a*s.opacity));
            c.drawPath(plateShape,p);p.setShader(null);
            c.save();c.clipPath(plateShape);
            // Static patina and stone grain: no bitmaps, noise shaders or per-frame random numbers.
            stroke(0xffb39869,a*.18f*s.opacity,.75f);c.drawPath(grain,p);
            stroke(0xff080706,a*.60f*s.opacity,.85f);c.drawPath(scars,p);
            halo(c,78,96,88,a*s.intensity*.32f);
            halo(c,485,96,64,a*s.intensity*.15f);
            c.restore();
            if(s.border){
                stroke(0xff080604,a*.93f,5);c.drawPath(plateShape,p);
                stroke(0xffb18d57,a*.75f,2.4f);
                p.setShader(metal);p.setAlpha((int)(255*a));
                if(edge<1f){traceFrame(c,frameLeft,edge);traceFrame(c,frameRight,edge);}
                else c.drawPath(plateShape,p);
                p.setShader(null);
                stroke(0xffd8b67d,a*.34f*edge,.75f);
                c.drawLine(39,38,501,38,p);c.drawLine(39,156,501,156,p);
                stroke(0xffead5a4,a*.37f*edge,.7f);c.drawPath(scratches,p);
            }
            if(s.ornament){
                stroke(0xffbc9761,railA*.72f,1.15f);
                for(int i=0;i<4;i++){
                    c.save();c.translate(i%2==0?29:511,i<2?39:155);
                    c.scale(i%2==0?1:-1,i<2?1:-1);c.drawPath(filigree,p);c.restore();
                }
                float tx=s.showIcon?135:40, right=s.showSeal?424:491, mid=(tx+right)/2;
                p.setShader(rail);p.setStyle(Paint.Style.STROKE);p.setAlpha((int)(255*railA));p.setStrokeWidth(1);
                c.drawLine(mid-(mid-tx)*edge,137,mid+(right-mid)*edge,137,p);p.setShader(null);
                diamond(c,mid,137,3.5f,0xffc7a36b,railA);
                for(int i=0;i<s.tier.ordinal()+1;i++){
                    diamond(c,mid-10-i*7,137,1.8f,0xffc7a36b,railA*.8f);
                    diamond(c,mid+10+i*7,137,1.8f,0xffc7a36b,railA*.8f);
                }
            }
            if(s.showIcon&&iconA>0){
                c.save();c.translate(78,95+5*(1-stage(t,.10f,.65f)));
                fill(0xff090806,iconA*.94f);c.drawPath(crest,p);
                stroke(0xff9c7948,iconA,2.5f);c.drawPath(crest,p);
                c.save();c.scale(.87f,.87f);stroke(0xffd3b477,iconA*.49f,.9f);c.drawPath(crest,p);c.restore();
                halo(c,0,0,36,iconA*s.intensity*.45f);
                drawEmblem(c,s.icon,s.artwork,0,-2,49*s.iconScale,iconA);
                c.restore();
            }
            float tx=s.showIcon?135:40;
            c.save();if(cinematic)c.translate(0,4*(1-stage(t,.32f,.86f)));
            text(c,heading,tx,63,14,SERIF,0xffc4a36d,textA,false);
            text(c,title,tx+1,92,27,SERIF,0xff0a0805,textA*.95f,false);
            text(c,title,tx,90,27,SERIF,0xfff1e1be,textA,false);
            text(c,description,tx,113,17,SANS,0xffc7b99d,textA,false);
            c.restore();
            if(s.showSeal&&sealA>0){
                float x=477,y=96;
                float stamp=cinematic?1+.18f*(1-stage(t,.48f,.92f)):1;
                c.save();c.translate(x,y);c.scale(stamp,stamp);
                fill(0xff251b12,sealA*.98f);c.drawCircle(0,0,29,p);
                stroke(0xff936e3f,sealA,2);c.drawCircle(0,0,29,p);
                stroke(0xffd2b478,sealA*.55f,.8f);c.drawCircle(0,0,25,p);
                for(int i=0;i<12;i++){c.save();c.rotate(i*30);c.drawLine(0,-26,0,-23,p);c.restore();}
                drawEmblem(c,s.seal,s.sealArtwork,0,0,29*s.iconScale,sealA);
                c.restore();
                if(s.showFxLabel)text(c,caption,x,145,12,SANS,0xffc7a36b,sealA,true);
            }
            c.restore();
        }
        void drawEmblem(Canvas c,Glyph glyph,Bitmap b,float x,float y,float sz,float a){
            if(b!=null&&!b.isRecycled()&&b.getWidth()>0&&b.getHeight()>0){
                float k=Math.min(sz/b.getWidth(),sz/b.getHeight());float w=b.getWidth()*k,h=b.getHeight()*k;
                imageRect.set(x-w/2,y-h/2,x+w/2,y+h/2);fill(Color.WHITE,a);c.drawBitmap(b,null,imageRect,p);return;
            }
            c.save();c.translate(x,y);c.scale(sz/48,sz/48);stroke(s.color,a,3.0f);
            switch(glyph){
                case FLAME:path.reset();path.moveTo(0,-22);path.cubicTo(15,-8,3,-6,12,1);path.cubicTo(18,6,18,19,2,22);path.cubicTo(-15,23,-21,6,-10,-5);path.cubicTo(-9,3,-2,5,-3,-2);path.cubicTo(-7,-10,0,-13,0,-22);c.drawPath(path,p);break;
                case CUP:line(c,false,-14,-17,14,-17,11,-3,5,5,-5,5,-11,-3,-14,-17);line(c,false,-14,-13,-21,-13,-20,-3,-11,1);line(c,false,14,-13,21,-13,20,-3,11,1);line(c,false,0,5,0,15,-10,15,-10,20,10,20,10,15,0,15);break;
                case BOOK:line(c,true,0,-12,-17,-17,-20,-13,-20,15,0,20,20,15,20,-13,17,-17,0,-12);c.drawLine(0,-12,0,20,p);break;
                case CROWN:line(c,true,-20,-10,-9,1,0,-17,9,1,20,-10,15,13,-15,13);c.drawLine(-14,19,14,19,p);break;
                case DIAMOND:line(c,true,-12,-17,12,-17,21,-4,0,22,-21,-4);line(c,false,-21,-4,21,-4);line(c,false,-12,-17,0,22,12,-17);break;
                case MOON:c.drawArc(-20,-21,20,21,50,255,false,p);c.drawArc(-2,-23,23,6,35,195,false,p);line(c,false,13,-11,17,-15,21,-11,17,-7,13,-11);break;
                case SUN:c.drawCircle(0,0,10,p);for(int i=0;i<8;i++){double q=i*Math.PI/4;c.drawLine((float)Math.cos(q)*15,(float)Math.sin(q)*15,(float)Math.cos(q)*22,(float)Math.sin(q)*22,p);}break;
                case ORBIT:c.drawCircle(0,0,17,p);c.drawCircle(0,0,5,p);c.drawCircle(-15,-9,4,p);c.drawCircle(15,9,4,p);break;
                case SHIELD:line(c,true,-18,-17,0,-21,18,-17,16,6,0,22,-16,6);line(c,false,0,-16,0,14);break;
                case LEAF:path.reset();path.moveTo(-16,18);path.cubicTo(-27,-7,-3,-20,20,-20);path.cubicTo(22,7,8,23,-16,18);c.drawPath(path,p);c.drawLine(-19,23,12,-12,p);break;
                case BELL:path.reset();path.moveTo(-19,12);path.cubicTo(-7,4,-17,-17,0,-18);path.cubicTo(17,-17,7,4,19,12);path.close();c.drawPath(path,p);c.drawCircle(0,17,3,p);break;
                default:line(c,true,0,-22,6,-6,22,0,6,6,0,22,-6,6,-22,0,-6,-6);break;
            }
            c.restore();
        }
        void line(Canvas c,boolean closed,float... xy){path.reset();path.moveTo(xy[0],xy[1]);for(int i=2;i<xy.length;i+=2)path.lineTo(xy[i],xy[i+1]);if(closed)path.close();c.drawPath(path,p);}
        void particles(Canvas c,float t){
            float emissionEnd=in+s.hold;
            float lifetime=Math.max(.4f,Math.min(7.8f,s.tail+out+.35f));
            float cycle=lifetime+(.12f/s.speed);
            float residual=t>visible?(s.tail>0?1-ease((t-visible)/s.tail):0):1;
            for(int i=0;i<phase.length;i++){
                float first=phase[i]*Math.min(cycle,.8f);
                float last=Math.min(t,emissionEnd);
                if(last<first)continue;
                float birth=first+(float)Math.floor((last-first)/cycle)*cycle;
                float age=t-birth,u=age/lifetime;
                if(u>=1)continue;
                float a=(.35f+size[i]*.65f)*ease(age/.15f)*(1-ease(u))*s.intensity*residual;
                float bx=i%3==0?78:35+seedX[i]*470,by=i%3==0?124:105+seedY[i]*48;
                float q=phase[i]*6.283185f+t*s.speed;
                float x=bx+drift[i]*age*25*s.speed,y=by-age*(11+seedY[i]*22)*s.speed;
                switch(s.fx){
                    case ABYSS:x=477+(float)Math.cos(q)*(23+age*17);y=78+(float)Math.sin(q)*(18+age*9);break;
                    case DIVINE:x=bx+drift[i]*age*22;y=by-age*(13+size[i]*18);break;
                    case SORCERY:x=477+(float)Math.cos(q*1.25f+i)* (25+age*18);y=78+(float)Math.sin(q*1.25f+i)*(19+age*12);break;
                    case FROST:y=by+age*14;x+=Math.sin(q)*9;break;
                    case STEEL:x=bx+drift[i]*age*48;y=by-age*38+age*age*13;break;
                    case NATURE:x+=Math.sin(q)*12;y=by-age*17;break;
                    case PLATINUM:x=bx+drift[i]*age*35;y=by-age*(17+size[i]*30);break;
                    default:x+=Math.sin(q*2)*6;break;
                }
                if(x<3||x>537||y<3||y>217)continue;
                float r=.55f+size[i]*1.6f;
                if(i%7==0)halo(c,x,y,r*4,a*.45f);
                if(s.fx==Fx.SORCERY||s.fx==Fx.PLATINUM||s.fx==Fx.FROST){
                    c.save();c.rotate(q*50,x,y);diamond(c,x,y,r,s.color,a);c.restore();
                }else if(s.fx==Fx.EMBER||s.fx==Fx.STEEL){stroke(s.color,a,r);c.drawLine(x,y,x-drift[i]*2,y+2+r,p);}
                else{fill(s.color,a);c.drawCircle(x,y,r,p);}
                if(i%8==0&&(s.fx==Fx.EMBER||s.fx==Fx.STEEL)){stroke(s.color,a*.25f,.7f);c.drawLine(x,y,x-drift[i]*3,y+4,p);}
            }
        }
    }
}

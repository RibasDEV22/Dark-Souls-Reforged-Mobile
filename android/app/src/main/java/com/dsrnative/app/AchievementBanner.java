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

/** Android-only cinematic achievement renderer. Native IDs enter through AchievementNotices;
 * the developer Studio uses the same renderer for previews. */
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
        String heading="ACHIEVEMENT UNLOCKED", title="", description="";
        String fxLabel="EMBER";
        Fx fx=Fx.EMBER; Glyph icon=Glyph.FLAME, seal=Glyph.STAR;
        Tier tier=Tier.BRONZE; Anchor anchor=Anchor.TOP_RIGHT; Motion motion=Motion.CINEMATIC;
        int color=Fx.EMBER.tint, particles=64;
        float hold=3, tail=1.5f, intensity=.85f, scale=.90f, opacity=.94f, speed=1, iconScale=1;
        boolean border=true, ornament=true, showIcon=true, showSeal=true, showFxLabel=true;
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
    private static final float BANNER_SIZE_FACTOR=.85f; // relative to the original layout, including custom scale
    private final GameActivity activity;
    private final Handler ui=new Handler(Looper.getMainLooper());
    private final ArrayDeque<Spec> queue=new ArrayDeque<>();
    private EnhancedDialog editor;
    private Thread catalogWorker;
    private int catalogGeneration;
    private AchievementCatalog cachedCatalog;
    private String cachedKey="";
    private Scene scene;
    private Spec draft=new Spec();
    private final AchievementProfiles profiles;
    private int selectedId=-1;
    private int generation;
    private boolean pending;
    AchievementBanner(GameActivity activity){this.activity=activity;this.profiles=new AchievementProfiles(activity);}
    private boolean activeWindow(){return !activity.isFinishing()&&!activity.isDestroyed();}
    private boolean allowed(){return activity.developerActive()&&activeWindow();}
    private int dp(float n){return EnhancedDialog.dp(activity,n);}
    private static String trim(String s,int n){if(s==null)return "";s=s.replace('\n',' ').trim();return s.length()>n?s.substring(0,n):s;}
    private static float clamp(float v,float lo,float hi){return Float.isNaN(v)?lo:Math.max(lo,Math.min(hi,v));}
    private static float ease(float v){v=clamp(v,0,1);return v*v*(3-2*v);}
    private static float cinematicEase(float v){v=clamp(v,0,1);return v*v*v*(v*(6*v-15)+10);}
    private static float settle(float v){v=1-clamp(v,0,1);return 1-v*v*v;}
    private static int alpha(int c,float a){return (c&0xffffff)|((int)(255*clamp(a,0,1))<<24);}
    private static int mix(int a,int b,float t){
        return Color.rgb(Math.round(Color.red(a)+(Color.red(b)-Color.red(a))*t),
            Math.round(Color.green(a)+(Color.green(b)-Color.green(a))*t),
            Math.round(Color.blue(a)+(Color.blue(b)-Color.blue(a))*t));
    }
    // Main-thread preview API. Queue is bounded, snapshots prevent editor mutation during playback.
    void enqueue(Spec spec){
        if(!allowed()||spec==null)return;
        if(queue.size()>=8)queue.removeFirst();
        queue.addLast(spec.normalized());if(scene==null&&!pending)next();
    }
    void preview(Spec spec){clearPlayback();enqueue(spec);}
    void enqueueRuntime(int id){
        if(!activeWindow()||id<0||id>=AchievementDefinitions.COUNT)return;
        Spec spec=profiles.load(id,null,null);
        if(!profiles.hasCustomization(id))spec.heading="CONQUISTA";
        queue.addLast(spec);
        if(scene==null&&!pending)next();
    }
    private void next(){
        if(!activeWindow()){clearPlayback();return;}
        Spec s=queue.pollFirst();if(s==null)return;
        final int token=generation;pending=true;
        ui.postDelayed(new Runnable(){
            int attempts=24;
            @Override public void run(){
                if(token!=generation)return;
                if(!activeWindow()){clearPlayback();return;}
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
        width=Math.max(1,Math.round(width*BANNER_SIZE_FACTOR));
        height=Math.max(1,Math.round(height*BANNER_SIZE_FACTOR));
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
    void clear(){clearPlayback();cancelCatalog();if(editor!=null)editor.dismiss();}
    private void cancelCatalog(){catalogGeneration++;if(catalogWorker!=null){catalogWorker.interrupt();catalogWorker=null;}}
    private EditText field(LinearLayout body,String label,String value,int max){
        caption(body,label);EditText e=new EditText(activity);e.setSingleLine(true);
        e.setFilters(new InputFilter[]{new InputFilter.LengthFilter(max)});e.setText(value);
        EnhancedDialog.styleField(e);body.addView(e);return e;
    }
    private void caption(LinearLayout body,String text){
        TextView v=EnhancedDialog.text(activity,text,12,0xffc9b9d5);v.setPadding(0,dp(10),0,dp(4));body.addView(v);
    }
    private interface Change {void set(int value);}
    private void slider(LinearLayout body,String name,int min,int max,int current,Change fn){
        TextView label=EnhancedDialog.text(activity,name+" · "+current,12,0xffe5dce8);body.addView(label);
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
        Switch b=new Switch(activity);b.setText(label);b.setTextColor(0xffe0d6e8);b.setChecked(checked);
        b.setOnCheckedChangeListener((v,on)->fn.set(on?1:0));body.addView(b);
    }
    private static String[] names(Enum<?>[] values){String[] out=new String[values.length];for(int i=0;i<values.length;i++)out[i]=values[i].name();return out;}
    void open(){
        if(!allowed()||editor!=null)return;clearPlayback();
        final int editingId=selectedId;
        AchievementCatalog.Entry selected=cachedCatalog==null?null:cachedCatalog.entries.get(editingId);
        final Spec s=editingId<0?draft.copy():profiles.load(editingId,
            selected==null?"":selected.name,selected==null?"":selected.description);
        LinearLayout body=new LinearLayout(activity);body.setOrientation(LinearLayout.VERTICAL);
        body.addView(EnhancedDialog.text(activity,editingId<0?
            "REFORGED / ACHIEVEMENT STUDIO · Local visual preview only":
            "REFORGED / ACHIEVEMENT #"+editingId+" · "+(profiles.hasCustomization(editingId)?"Saved visual":"Default visual"),
            12,0xffc5afdf));
        caption(body,"DISCOVERED GAME ACHIEVEMENTS");
        TextView catalogStatus=EnhancedDialog.text(activity,"Reading local game data…",12,0xffc9b9d5);
        body.addView(catalogStatus);
        TextView rescan=EnhancedDialog.action(activity,"Rescan game files",false);body.addView(rescan);
        LinearLayout catalogRows=new LinearLayout(activity);catalogRows.setOrientation(LinearLayout.VERTICAL);
        body.addView(catalogRows);
        if(editingId>=0){
            TextView reset=EnhancedDialog.action(activity,"Reset this achievement to its defaults",false);
            body.addView(reset);
            reset.setOnClickListener(v->{profiles.reset(editingId);reopenFor(editingId);});
        }
        TextView clearPreview=EnhancedDialog.action(activity,"Clear preview",false);
        clearPreview.setOnClickListener(v->clearPlayback());body.addView(clearPreview);
        caption(body,"PREVIEW CONTENT");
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
        toggle(body,"Frame / perimeter light",s.border,i->s.border=i!=0);
        toggle(body,"Ornamental divider",s.ornament,i->s.ornament=i!=0);
        toggle(body,"Achievement icon",s.showIcon,i->s.showIcon=i!=0);
        toggle(body,"FX seal",s.showSeal,i->s.showSeal=i!=0);
        toggle(body,"FX caption",s.showFxLabel,i->s.showFxLabel=i!=0);
        Runnable capture=()->{
            s.heading=heading.getText().toString();s.title=title.getText().toString();
            s.description=description.getText().toString();s.fxLabel=fxLabel.getText().toString();
            try{s.color=Color.parseColor(color.getText().toString().trim());}
            catch(IllegalArgumentException ex){s.color=s.fx.tint;}
        };
        editor=new EnhancedDialog.Builder(activity).setTitle(
            editingId<0?"Achievement Studio · Reforged":"Achievement #"+editingId+" · Reforged").setView(body)
            .setNegativeButton("Close",null)
            .setNeutralButton(editingId<0?"Clear":"Save achievement",(d,w)->{
                if(!allowed())return;
                if(editingId<0)clearPlayback();
                else{capture.run();profiles.save(editingId,s);}
            })
            .setPositiveButton("Preview in game",(d,w)->{
                if(!allowed())return;
                capture.run();draft=s.normalized();preview(draft);
            }).create();
        final EnhancedDialog opened=editor;
        editor.setOnDismissListener(d->{if(editor==opened){editor=null;cancelCatalog();}});GameActivity.showImmersive(editor);
        rescan.setOnClickListener(v->loadCatalog(catalogStatus,catalogRows,title,description,true));
        loadCatalog(catalogStatus,catalogRows,title,description,false);
    }
    private void reopenFor(int id){
        if(!allowed())return;
        selectedId=id;
        if(editor!=null){editor.dismiss();ui.post(this::open);}
        else open();
    }
    private void loadCatalog(TextView status,LinearLayout rows,EditText title,EditText description,boolean force){
        cancelCatalog();rows.removeAllViews();
        final String root=SettingsMenu.itemGameDirectory(),lang=Strings.itemLanguage();
        if(root==null||root.isEmpty()){
            showCatalog(new AchievementCatalog(),status,rows,title,description);
            status.setText("Game files unavailable. All 41 original slots can still be configured locally; names and triggers are unverified.");
            return;
        }
        java.io.File folder=new java.io.File(root);
        final String key=root+"|"+lang+"|"+new java.io.File(folder,"dvdbnd0.bhd5").lastModified()+"|"+
            new java.io.File(folder,"dvdbnd1.bhd5").lastModified()+"|"+new java.io.File(folder,"event").lastModified();
        if(!force&&cachedCatalog!=null&&key.equals(cachedKey)){showCatalog(cachedCatalog,status,rows,title,description);return;}
        final int token=catalogGeneration;status.setText("Scanning local game events and text…");
        // Separate handler: playback cancellation must not discard the worker completion.
        final Handler resultHandler=new Handler(Looper.getMainLooper());
        catalogWorker=new Thread(()->{
            AchievementCatalog found=null;
            try{found=new GameItemArchive(folder).achievements(lang);}catch(RuntimeException ex){
                android.util.Log.w("DSRNative","Achievement catalog scan failed",ex);
            }
            final AchievementCatalog result=found;
            if(Thread.currentThread().isInterrupted())return;
            resultHandler.post(()->{
                if(token!=catalogGeneration||editor==null||!allowed())return;
                catalogWorker=null;
                if(result==null){
                    showCatalog(new AchievementCatalog(),status,rows,title,description);
                    status.setText("Scan failed. Verify the game files and retry. Local visual profiles remain editable.");
                    return;
                }
                cachedCatalog=result;cachedKey=key;
                showCatalog(result,status,rows,title,description);
            });
        },"AchievementCatalog");
        catalogWorker.start();
    }
    private void showCatalog(AchievementCatalog data,TextView status,LinearLayout rows,EditText title,EditText description){
        rows.removeAllViews();
        int complete=0;for(AchievementCatalog.Entry e:data.entries.values())if(!e.name.isEmpty()&&!e.description.isEmpty())complete++;
        status.setText(data.entries.size()+" discovered IDs · "+complete+" with name and description · "+
            data.eventFiles+" EMEVD ("+data.eventRefs+" refs) · "+data.esdFiles+" ESD ("+data.esdRefs+" refs) · "+data.paramTables+" PARAM tables / "+data.paramRows+" rows / "+data.paramRefs+" native award references · "+data.paramRejected+" rejected PARAM · "+data.rejectedFiles+" rejected EMEVD · "+data.rejectedEsd+" rejected ESD · "+
            data.unresolvedParameters+" unresolved event awards · "+data.unresolvedEsd+" unresolved ESD awards · "+data.textTables+" dedicated text tables / "+data.messageMembers+" FMGs in "+data.messageBundles+" bundles · "+data.archiveProbed+"/"+data.archiveEntries+" archive entries probed · "+data.archiveCandidates+" additional script containers · "+data.archiveRejected+" archive errors"+(data.archiveLimited?" · scan limit reached":"")+"\nOriginal ID references: "+data.verifiedOriginalIds()+"/41 · Missing: "+data.missingOriginalIds()+
            (data.entries.isEmpty()?"\nNo verified achievement entries in the readable files.":""));
        // The executable has 41 trophy slots. Keep every slot editable even when
        // local discovery finds no metadata or award reference for that ID.
        for(int id=0;id<AchievementDefinitions.COUNT;id++)addCatalogRow(rows,id,data.entries.get(id));
        for(AchievementCatalog.Entry e:data.entries.values())
            if(e.id>=AchievementDefinitions.COUNT)addCatalogRow(rows,e.id,e);
    }
    private void addCatalogRow(LinearLayout rows,int id,AchievementCatalog.Entry entry){
        String name=entry==null?"":entry.name,description=entry==null?"":entry.description;
        boolean custom=profiles.hasCustomization(id);
        AchievementBanner.Spec spec=profiles.load(id,name,description);
        TextView button=EnhancedDialog.action(activity,"#"+id+" · "+spec.title+
            (custom?" · customized":""),false);
        rows.addView(button);
        String evidence=entry==null?"No reference found in local game files":
            entry.origins.isEmpty()?"Text ID only; award trigger not verified":
            android.text.TextUtils.join(" | ",entry.origins);
        TextView details=EnhancedDialog.text(activity,
            spec.description+"\n"+evidence+
            (name.isEmpty()||name.equals(spec.title)?"":"\nGame title: "+name)+
            (entry==null||entry.textSource.isEmpty()?"":"\nText: "+entry.textSource),
            12,0xffc6becd);
        details.setPadding(dp(6),0,dp(6),dp(8));rows.addView(details);
        button.setOnClickListener(v->reopenFor(id));
    }
    private static final Typeface SERIF=Typeface.create("serif",Typeface.BOLD), SANS=Typeface.create("sans-serif-medium",Typeface.NORMAL);
    private final class Scene extends View {
        final Spec s;final Runnable done;final Paint p=new Paint(Paint.ANTI_ALIAS_FLAG|Paint.FILTER_BITMAP_FLAG);
        final Path path=new Path(), trace=new Path(), engravings=new Path(), grain=new Path();
        final PathMeasure frameLeft=new PathMeasure(), frameRight=new PathMeasure();
        final RectF box=new RectF(21,32,519,162), imageRect=new RectF();
        final LinearGradient plate,rail,shine,bevel;final RadialGradient glow;
        final float[] orbitCos,orbitSin;
        final int highlight, shadowTint;
        final float[] seedX,seedY,phase,size,drift;
        final String title,description,heading,caption;
        final float in,out,visible,end;long start=-1;boolean stopped;
        Scene(Spec s,Runnable done){
            super(activity);this.s=s;this.done=done;
            in=s.motion==Motion.REDUCED?.18f:s.motion==Motion.SOFT?.38f:1.20f;
            // Two mirrored paths meet at the bottom center; measured once, reused every frame.
            frameLeft.setPath(frameHalf(false),false);
            frameRight.setPath(frameHalf(true),false);
            out=s.motion==Motion.REDUCED?.18f:s.motion==Motion.SOFT?.40f:.86f;
            visible=in+s.hold+out;end=visible+s.tail;
            highlight=mix(s.color,0xfffff1d4,.42f);
            shadowTint=mix(s.color,0xff15101a,.86f);
            plate=new LinearGradient(21,32,519,162,new int[]{mix(0xff171218,s.color,.10f),0xff100f17,shadowTint},null,Shader.TileMode.CLAMP);
            bevel=new LinearGradient(0,32,0,162,new int[]{highlight,s.color,shadowTint,s.color},new float[]{0,.24f,.72f,1},Shader.TileMode.CLAMP);
            Random texture=new Random(0x524547L);
            for(int i=0;i<180;i++){
                float x=23+texture.nextFloat()*494,y=34+texture.nextFloat()*126;
                grain.moveTo(x,y);grain.rLineTo(.5f+texture.nextFloat()*2,.2f);
            }
            // Delicate etched corners retain the original silhouette rather than a new frame.
            engravings.moveTo(0,12);engravings.quadTo(0,0,13,0);
            engravings.moveTo(4,9);engravings.quadTo(7,4,12,4);
            engravings.moveTo(13,0);engravings.lineTo(22,0);
            engravings.moveTo(0,12);engravings.lineTo(0,19);
            rail=new LinearGradient(125,0,480,0,new int[]{alpha(s.color,0),alpha(s.color,.75f),alpha(s.color,0)},null,Shader.TileMode.CLAMP);
            shine=new LinearGradient(0,0,110,0,new int[]{alpha(s.color,0),alpha(s.color,.48f),alpha(s.color,0)},null,Shader.TileMode.CLAMP);
            glow=new RadialGradient(0,0,1,new int[]{alpha(s.color,.40f),alpha(s.color,.12f),alpha(s.color,0)},null,Shader.TileMode.CLAMP);
            int n=s.particles;seedX=new float[n];seedY=new float[n];phase=new float[n];size=new float[n];drift=new float[n];
            orbitCos=new float[12];orbitSin=new float[12];
            for(int i=0;i<12;i++){double q=i*Math.PI/6;orbitCos[i]=(float)Math.cos(q);orbitSin[i]=(float)Math.sin(q);}
            Random rng=new Random(0x52464f52L+s.fx.ordinal()*917L);
            for(int i=0;i<n;i++){seedX[i]=rng.nextFloat();seedY[i]=rng.nextFloat();phase[i]=rng.nextFloat();size[i]=rng.nextFloat();drift[i]=rng.nextFloat()*2-1;}
            float room=(s.showSeal?436:501)-(s.showIcon?130:39)-8;
            title=fit(s.title,27,SERIF,room);description=fit(s.description,15,SANS,room);
            heading=fit(s.heading,12,SANS,room);caption=fit(s.fxLabel,11,SANS,72);
        }
        Path frameHalf(boolean right){
            Path f=new Path();
            float edge=right?519:21, inner=right?511:29;
            f.moveTo(270,32);f.lineTo(inner,32);
            f.quadTo(edge,32,edge,40);f.lineTo(edge,154);
            f.quadTo(edge,162,inner,162);f.lineTo(270,162);
            return f;
        }
        float stage(float t,float begin,float finish){
            return s.motion==Motion.CINEMATIC?cinematicEase((t/in-begin)/(finish-begin)):1f;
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
            float a=t<in?(s.motion==Motion.CINEMATIC?settle(t/in):ease(t/in)):t<in+s.hold?1:1-cinematicEase((t-in-s.hold)/out);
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
            float pulse=s.motion==Motion.REDUCED?1f:.84f+.16f*(float)Math.sin(t*2.1f*s.speed);
            float form=stage(t,.02f,.57f), height=stage(t,.09f,.62f);
            float edge=stage(t,.12f,.85f);
            float iconA=a*stage(t,.25f,.68f), textA=a*stage(t,.34f,.78f);
            float sealA=a*stage(t,.45f,.89f), railA=a*stage(t,.52f,.96f);
            float brandA=a*stage(t,.68f,.98f);
            float exit=cinematic?cinematicEase((t-in-s.hold)/out):0;
            float textExit=cinematic?cinematicEase((t-in-s.hold)/(out*.72f)):0;
            textA*=1-.75f*textExit;sealA*=1-.55f*textExit;
            if(cinematic)c.translate(0,5*(1-form)-5*exit);
            // A luminous central seed becomes a horizontal line, then the plate unfolds.
            if(cinematic&&t<in&&s.intensity>0){
                float seed=stage(t,0,.15f)*(1-stage(t,.24f,.66f));
                halo(c,270,97,30+form*28,seed*s.intensity*.8f);
                halo(c,76,86,25+form*36,seed*s.intensity*.35f);
                stroke(s.color,seed*s.intensity,1.1f);
                c.drawLine(270-249*form,97,270+249*form,97,p);
                diamond(c,270,97,3+2*seed,s.color,seed*s.intensity);
                float wave=stage(t,.10f,.70f), waveA=seed*(1-wave)*s.intensity;
                stroke(highlight,waveA*.72f,1);
                c.drawOval(270-190*wave,97-28*wave,270+190*wave,97+28*wave,p);
            }
            c.save();
            float widthReveal=form*(1-.045f*exit), heightReveal=height*(1-.12f*exit);
            c.clipRect(270-253*widthReveal,97-72*heightReveal,270+253*widthReveal,97+72*heightReveal);
            fill(Color.BLACK,.28f*a);c.drawRoundRect(17,38,523,169,10,10,p);
            p.setShader(plate);p.setStyle(Paint.Style.FILL);p.setAlpha((int)(255*a*s.opacity));
            c.drawRoundRect(box,8,8,p);p.setShader(null);
            c.save();c.clipRect(box);
            stroke(highlight,a*.075f*s.opacity,.65f);c.drawPath(grain,p);
            halo(c,84,88,112,a*s.intensity*.45f);halo(c,485,89,94,a*s.intensity*.30f);
            halo(c,270,151,115,a*s.intensity*.12f*pulse);
            if(cinematic&&t<in+1.0f&&s.intensity>0){
                float sweep=cinematicEase((t-in*.20f)/(in*.80f+1.0f));
                c.save();c.translate(-110+650*sweep,0);p.setShader(shine);
                p.setStyle(Paint.Style.FILL);p.setAlpha((int)(100*a*s.intensity));
                c.drawRect(0,32,110,162,p);p.setShader(null);c.restore();
            }
            c.restore();
            c.restore();
            if(s.border){
                stroke(s.color,a*.72f,1.4f);p.setShader(bevel);p.setAlpha((int)(220*a));
                if(edge<1f){traceFrame(c,frameLeft,edge);traceFrame(c,frameRight,edge);}
                else c.drawRoundRect(box,8,8,p);
                p.setShader(null);
                float detail=a*stage(t,.52f,.93f);
                stroke(s.color,detail*.16f,1);c.drawRoundRect(25,36,515,158,6,6,p);
                stroke(s.color,detail*.88f,1.5f);
                for(int i=0;i<4;i++){float x=i%2==0?29:511,y=i<2?40:154,dx=i%2==0?1:-1,dy=i<2?1:-1;c.drawLine(x,y,x+dx*18*edge,y,p);c.drawLine(x,y,x,y+dy*10*edge,p);}
                if(s.ornament){stroke(highlight,detail*.36f,.85f);for(int i=0;i<4;i++){c.save();c.translate(i%2==0?34:506,i<2?45:149);c.scale(i%2==0?1:-1,i<2?1:-1);c.drawPath(engravings,p);c.restore();}}
                if(s.motion!=Motion.REDUCED&&s.intensity>0&&edge>=1f){
                    float z=(t*s.speed*.38f)%1,xx=30+480*z;
                    halo(c,xx,32,16,a*s.intensity*pulse);halo(c,510-(xx-30),162,12,a*s.intensity*.55f);
                }
            }
            if(s.showIcon&&iconA>0){
                c.save();float lift=1-stage(t,.25f,.68f);c.translate(0,5*lift);
                fill(s.color,iconA*.09f);c.drawRoundRect(38,48,114,124,8,8,p);
                stroke(s.color,iconA*.5f,1);c.drawRoundRect(38,48,114,124,8,8,p);
                halo(c,76,86,45,iconA*s.intensity*.46f);
                stroke(highlight,iconA*.28f,.8f);c.drawRoundRect(41,51,111,121,6,6,p);
                float bloom=cinematic?stage(t,.25f,.45f)*(1-stage(t,.45f,.83f)):0;
                float emblemScale=cinematic?.88f+.12f*settle((t/in-.25f)/.43f)+.045f*bloom:1;
                halo(c,76,86,51,iconA*bloom*s.intensity*.75f);
                drawEmblem(c,s.icon,s.artwork,76,86,46*s.iconScale*emblemScale,iconA);
                c.restore();
            }
            float tx=s.showIcon?130:39;
            float headingA=textA*stage(t,.30f,.63f), titleA=textA*stage(t,.37f,.79f), descA=textA*stage(t,.46f,.91f);
            c.save();c.translate(0,3*(1-stage(t,.30f,.63f))-2*exit);
            text(c,heading,tx,60,12,SANS,highlight,headingA,false);c.restore();
            c.save();c.translate(5*(1-stage(t,.37f,.79f)),4*(1-stage(t,.37f,.79f))-2*exit);
            text(c,title,tx+1,89,27,SERIF,0xff08060c,titleA*.8f,false);
            text(c,title,tx,87,27,SERIF,0xfff5eff8,titleA,false);c.restore();
            c.save();c.translate(0,4*(1-stage(t,.46f,.91f))-2*exit);
            text(c,description,tx,110,15,SANS,0xffd3cad6,descA,false);c.restore();
            if(s.showSeal&&sealA>0){
                float x=477,y=78;
                halo(c,x,y,37,sealA*s.intensity*pulse);
                if(cinematic&&s.intensity>0&&t<in+1f){
                    float u=cinematicEase((t-in*.47f)/(in*.53f+.65f));
                    float flash=stage(t,.45f,.60f)*(1-u)*sealA*s.intensity;
                    float radius=19+19*u;
                    stroke(highlight,flash*.55f,.9f);c.drawCircle(x,y,radius,p);
                    for(int i=0;i<orbitCos.length;i++){
                        float xx=x+orbitCos[i]*radius, yy=y+orbitSin[i]*radius;
                        fill(highlight,flash*.70f);c.drawCircle(xx,yy,1.05f,p);
                    }
                }
                if(cinematic&&s.intensity>0){
                    c.save();c.rotate(t*15*s.speed,x,y);stroke(s.color,sealA*.30f*s.intensity,1);c.drawArc(x-25,y-25,x+25,y+25,12,95,false,p);c.drawArc(x-25,y-25,x+25,y+25,192,95,false,p);c.restore();
                }
                stroke(highlight,sealA*.22f,.8f);c.drawCircle(x,y,21,p);
                drawEmblem(c,s.seal,s.sealArtwork,x,y,33*s.iconScale,sealA);
                if(s.showFxLabel)text(c,caption,x,119,11,SANS,highlight,sealA,true);
            }
            // Signature occupies its own upper-right baseline above the FX seal.
            text(c,"REFORGED ACHIEVEMENT",443,45,10,SANS,s.color,brandA*.87f,true);
            if(s.ornament){
                float spread=stage(t,.52f,.96f);
                p.setShader(rail);p.setStyle(Paint.Style.STROKE);p.setAlpha((int)(255*railA));p.setStrokeWidth(1);
                c.drawLine(302-177*spread,140,302+178*spread,140,p);p.setShader(null);
                halo(c,302,140,20,railA*s.intensity*pulse);diamond(c,302,140,5,s.color,railA);
                diamond(c,302,140,2.2f,highlight,railA);
                for(int i=0;i<4;i++){diamond(c,302-42-i*34,140,1.5f,s.color,railA*.38f);diamond(c,302+42+i*34,140,1.5f,s.color,railA*.38f);}
                if(s.tier.ordinal()>0){
                    for(int i=0;i<s.tier.ordinal();i++){diamond(c,290-i*7,140,2.4f,s.color,railA*.8f);diamond(c,314+i*7,140,2.4f,s.color,railA*.8f);}
                }
                if(s.tier==Tier.PLATINUM){stroke(s.color,railA*.72f,1);c.drawCircle(302,140,9,p);}
            }
        }
        void drawEmblem(Canvas c,Glyph glyph,Bitmap b,float x,float y,float sz,float a){
            if(b!=null&&!b.isRecycled()&&b.getWidth()>0&&b.getHeight()>0){
                float k=Math.min(sz/b.getWidth(),sz/b.getHeight());float w=b.getWidth()*k,h=b.getHeight()*k;
                imageRect.set(x-w/2,y-h/2,x+w/2,y+h/2);fill(Color.WHITE,a);c.drawBitmap(b,null,imageRect,p);return;
            }
            c.save();c.translate(x,y);c.scale(sz/48,sz/48);stroke(s.color,a,2.3f);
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
                float a=(.35f+size[i]*.65f)*cinematicEase(age/.24f)*(1-cinematicEase(u))*s.intensity*residual;
                float bx=i%3==0?302:125+seedX[i]*355,by=i%3==0?140:70+seedY[i]*70;
                float q=phase[i]*6.283185f+t*s.speed;
                float wave=(float)Math.sin(q*.65f+phase[i]*4);
                float x=bx+drift[i]*age*25*s.speed,y=by-age*(11+seedY[i]*22)*s.speed;
                switch(s.fx){
                    case ABYSS:x=477+(float)Math.cos(q)*(23+age*17);y=78+(float)Math.sin(q)*(18+age*9);break;
                    case DIVINE:x=302+drift[i]*age*49;y=140-age*(19+size[i]*25);break;
                    case SORCERY:x=477+(float)Math.cos(q*1.25f+i)* (25+age*18);y=78+(float)Math.sin(q*1.25f+i)*(19+age*12);break;
                    case FROST:y=by+age*14;x+=Math.sin(q)*9;break;
                    case STEEL:x=bx+drift[i]*age*48;y=by-age*38+age*age*13;break;
                    case NATURE:x+=Math.sin(q)*12;y=by-age*17;break;
                    case PLATINUM:x=302+(float)Math.cos(q+i)*(30+age*37);y=140+(float)Math.sin(q+i)*(15+age*19);break;
                    default:x+=wave*(3+age*3);break;
                }
                if(x<3||x>537||y<3||y>217)continue;
                float r=.65f+size[i]*2.2f;
                if(i%6==0)halo(c,x,y,r*4,a*.62f);
                if(s.fx==Fx.SORCERY||s.fx==Fx.PLATINUM||s.fx==Fx.FROST){
                    c.save();c.rotate(q*50,x,y);diamond(c,x,y,r,s.color,a);c.restore();
                }else if(s.fx==Fx.EMBER||s.fx==Fx.STEEL){stroke(s.color,a,Math.max(.7f,r));c.drawLine(x,y,x-drift[i]*2.5f,y+r*2,p);fill(highlight,a*.8f);c.drawCircle(x,y,r*.55f,p);}
                else{fill(s.color,a);c.drawCircle(x,y,r,p);}
                if(i%5==0&&(s.fx==Fx.EMBER||s.fx==Fx.STEEL||s.fx==Fx.DIVINE)){stroke(s.color,a*.30f,.8f);c.drawLine(x,y,x-drift[i]*5,y+5,p);}
            }
        }
    }
}

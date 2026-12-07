package com.dsrnative.app;

import android.graphics.*;
import android.os.Handler;
import android.util.LruCache;
import java.io.*;
import java.nio.charset.StandardCharsets;
import java.util.*;
import java.util.concurrent.*;

/** Local item-resource resolver. Never touches inventory, networking, or the renderer.
 * Original artwork is read only from a player's own exported files. */
final class NativeItemResolver {
    static final class Item {
        final String name;
        final Bitmap icon;
        final boolean resolvedName, resolvedIcon;
        Item(String name,Bitmap icon){this(name,icon,false,false);}
        Item(String name,Bitmap icon,boolean resolvedName,boolean resolvedIcon){
            this.name=name;this.icon=icon;this.resolvedName=resolvedName;this.resolvedIcon=resolvedIcon;
        }
    }
    interface Result { void accept(Item item); }
    private final File dir;
    private final Handler ui;
    private final ExecutorService io=Executors.newSingleThreadExecutor();
    private final LruCache<String,Item> cache=new LruCache<>(128);
    private Map<Integer,String[]> catalog;
    private GameItemArchive gameArchive;
    private String gamePath="";
    private final Set<Integer> unresolved=new HashSet<>();
    private final Map<String,Map<Integer,String>> fmgNames=new HashMap<>();
    private volatile boolean closed;
    NativeItemResolver(File dir,Handler ui){this.dir=dir;this.ui=ui;}
    void close(){closed=true;io.shutdownNow();cache.evictAll();}
    static Item fallback(String name,Bitmap bitmap){return new Item(name,bitmap);}
    void resolve(int id,int candidate,Item fallback,Result result){
        if(closed)return;
        String lang=Strings.itemLanguage();
        String current=SettingsMenu.itemGameDirectory();
        String key=(current==null?"":current)+":"+id+":"+candidate+":"+lang;
        Item cached=cache.get(key);
        if(cached!=null){result.accept(cached);return;}
        try{io.execute(()->{
            if(closed)return;
            Item item;
            try{item=load(id,candidate,lang,current,fallback);}catch(Exception ex){item=fallback;}
            if(closed)return;
            // Keep names but retry unresolved original artwork on subsequent pickups.
            if(item.resolvedName&&item.resolvedIcon)cache.put(key,item);
            final Item ready=item;
            ui.post(()->{if(!closed)result.accept(ready);});
        });}catch(RejectedExecutionException ignored){}
    }
    private void prepare(String current){
        if(current==null)current="";
        if(!current.equals(gamePath)){
            gamePath=current;gameArchive=current.isEmpty()?null:new GameItemArchive(new File(current));
            fmgNames.clear();unresolved.clear();
        }
        if(catalog==null){
            try{catalog=loadCatalog();}catch(IOException|RuntimeException ex){catalog=new HashMap<>();}
        }
    }
    private String requestedWarmPath="",requestedWarmLanguage="";
    private GameItemArchive warmingArchive;
    // Called on the UI thread at startup and when the native game path becomes available.
    void warmUp(){
        if(closed)return;
        String current=SettingsMenu.itemGameDirectory(),lang=Strings.itemLanguage();
        if(current==null||current.isEmpty())return;
        if(current.equals(requestedWarmPath)&&Objects.equals(lang,requestedWarmLanguage))return;
        requestedWarmPath=current;requestedWarmLanguage=lang;
        try{io.execute(()->{
            if(closed)return;
            try{
                prepare(current);
                for(int category:new int[]{0,0x10000000,0x20000000,0x40000000}){
                    if(closed||Thread.currentThread().isInterrupted())return;
                    try{lookupFmgName(category,lang);}
                    catch(RuntimeException ex){android.util.Log.w("ItemResolver","Name prewarm skipped for category "+category,ex);}
                }
                GameItemArchive archive=gameArchive;
                if(archive!=null&&warmingArchive!=archive){
                    archive.warmMetadata();
                    warmingArchive=archive;
                    enqueueWarmBatch(archive,0,0);
                }
                android.util.Log.i("ItemResolver","Startup metadata warm-up complete; language="+lang);
            }catch(RuntimeException ex){android.util.Log.w("ItemResolver","Startup warm-up skipped",ex);}
        });}catch(RejectedExecutionException ignored){}
    }
    private void enqueueWarmBatch(GameItemArchive archive,int pack,int cursor){
        if(closed||pack>=GameItemArchive.warmPackCount())return;
        try{io.execute(()->{
            if(closed||gameArchive!=archive||Thread.currentThread().isInterrupted())return;
            int next=archive.warmIconBatch(pack,cursor);
            if(next<0)enqueueWarmBatch(archive,pack+1,0);
            else enqueueWarmBatch(archive,pack,next);
        });}catch(RejectedExecutionException ignored){}
    }
    private Item load(int code,int candidate,String lang,String current,Item fallback){
        prepare(current);
        String[] row=catalog.get(code);
        int id=code&0xfffffff,cat=code&0xf0000000;
        String name=fallback.name;
        boolean resolvedName=false;
        if(row!=null){
            String selected="pt".equals(lang)&&row.length>2&&!row[2].isEmpty()?row[2]:row[1];
            if(ItemNameTable.validName(selected)){name=selected;resolvedName=true;}
        }
        // Prefer localized names from a user's unpacked FMG tables, if present.
        String localized=null;
        try{localized=lookupFmgName(code,lang);}catch(RuntimeException ex){
            android.util.Log.w("ItemResolver","Name lookup failed",ex);
        }
        if(ItemNameTable.validName(localized)){name=localized;resolvedName=true;}
        // Icon resolution is independent of localized names.
        // An exact per-item export or verified catalog ID takes precedence.
        File direct=new File(new File(dir,"icons"),String.format(Locale.ROOT,"%08x_%d.png",cat,id));
        Bitmap icon=null;
        try{icon=readBitmap(direct);}catch(RuntimeException ignored){}
        int verified=-1;
        if(row!=null&&row.length>3){
            try{int v=Integer.parseInt(row[3]);if(v>=0&&v<=65535)verified=v;}catch(NumberFormatException ignored){}
        }
        int localId=-1;
        if(icon==null&&verified<0&&gameArchive!=null){
            try{localId=gameArchive.paramIcon(code);}
            catch(RuntimeException ex){android.util.Log.w("ItemResolver","Local icon ID lookup failed",ex);}
        }
        int iconId=verified>=0?verified:localId>=0?localId:candidate;
        if(unresolved.size()<512&&!unresolved.contains(code))
            android.util.Log.i("ItemResolver",String.format(Locale.ROOT,
                "icon lookup item=%08x native=%d local=%d verified=%d selected=%d",code,candidate,localId,verified,iconId));
        if(icon==null&&verified>=0){
            try{icon=readBitmap(new File(new File(dir,"by_icon"),verified+".png"));}catch(RuntimeException ignored){}
        }
        if(icon==null&&gameArchive!=null&&iconId>=0&&iconId<=65535){
            // A missing optional JNI hint must not prevent the independent archive lookup.
            try{gameArchive.setNativeTextureNames(SettingsMenu.nativeItemTextureNames());}
            catch(UnsatisfiedLinkError|RuntimeException ex){
                android.util.Log.d("ItemResolver","Optional texture hints unavailable",ex);
            }
            try{icon=gameArchive.icon(iconId);}
            catch(RuntimeException ex){android.util.Log.w("ItemResolver","Icon unavailable; keeping name",ex);}
        }
        if(icon==null&&iconId<0&&unresolved.size()<512&&!unresolved.contains(code))
            android.util.Log.w("ItemResolver","Icon ID unavailable for "+Integer.toHexString(code));
        if(unresolved.size()<512&&unresolved.add(code))
            android.util.Log.i("ItemResolver",String.format(Locale.ROOT,"item=%08x candidate=%d resolvedName=%s originalIcon=%s",code,candidate,resolvedName,icon!=null));
        return new Item(name,icon!=null?icon:fallback.icon,resolvedName,icon!=null);
    }
    // A lightweight, bounded FMG reader for locally unpacked DS1R tables.
    // No archive guessing, network downloads, or asset redistribution.
    private String lookupFmgName(int code,String lang){
        String type=ItemNameTable.category(code);
        int id=code&0xfffffff;
        if(type==null)return null;
        String key=lang+"/"+type;
        Map<Integer,String> table=fmgNames.get(key);
        if(table==null){
            table=gameArchive==null?new HashMap<>():ItemNameTable.decode(gameArchive.names(lang,type));
            Map<Integer,String> exported=readFmg(new File(new File(new File(dir,"fmg"),lang),type+".fmg"));
            for(Map.Entry<Integer,String> entry:exported.entrySet())table.putIfAbsent(entry.getKey(),entry.getValue());
            if(!table.isEmpty()){
                if(fmgNames.size()>=8)fmgNames.clear();
                fmgNames.put(key,table);
            }
        }
        return table.get(id);
    }
    private static Map<Integer,String> readFmg(File file){
        if(!file.isFile()||file.length()<28||file.length()>8*1024*1024)return new HashMap<>();
        try(RandomAccessFile in=new RandomAccessFile(file,"r")){
            byte[] raw=new byte[(int)in.length()];in.readFully(raw);return ItemNameTable.decode(raw);
        }catch(IOException|RuntimeException ignored){return new HashMap<>();}
    }
    private Map<Integer,String[]> loadCatalog()throws IOException{
        Map<Integer,String[]> result=new HashMap<>();
        File file=new File(dir,"items.tsv");
        if(!file.isFile()||file.length()>2*1024*1024)return result;
        try(BufferedReader in=new BufferedReader(new InputStreamReader(new FileInputStream(file),StandardCharsets.UTF_8))){
            String line;while((line=in.readLine())!=null&&result.size()<16000){
                if(line.startsWith("#")||line.length()>512)continue;
                String[] fields=line.split("\t",-1);
                if(fields.length<2||fields.length>4)continue;
                try{int id=(int)Long.parseLong(fields[0],16);result.put(id,fields);}catch(NumberFormatException ignored){}
            }
        }
        return result;
    }
    private static Bitmap readBitmap(File file){
        if(!file.isFile()||file.length()>4*1024*1024)return null;
        BitmapFactory.Options opts=new BitmapFactory.Options();opts.inJustDecodeBounds=true;
        BitmapFactory.decodeFile(file.getPath(),opts);
        if(opts.outWidth<=0||opts.outHeight<=0||opts.outWidth>2048||opts.outHeight>2048)return null;
        int sample=1;
        while(Math.max(opts.outWidth,opts.outHeight)/sample>128)sample*=2;
        opts.inJustDecodeBounds=false;opts.inSampleSize=sample;opts.inPreferredConfig=Bitmap.Config.ARGB_8888;
        Bitmap b=BitmapFactory.decodeFile(file.getPath(),opts);
        if(b==null)return null;
        float scale=Math.min(1f,64f/Math.max(b.getWidth(),b.getHeight()));
        if(scale<1)b=Bitmap.createScaledBitmap(b,Math.max(1,Math.round(b.getWidth()*scale)),Math.max(1,Math.round(b.getHeight()*scale)),true);
        if(b.getWidth()==b.getHeight())return b;
        Bitmap square=Bitmap.createBitmap(64,64,Bitmap.Config.ARGB_8888);
        Canvas c=new Canvas(square);c.drawBitmap(b,(64-b.getWidth())/2f,(64-b.getHeight())/2f,null);return square;
    }
    static Shader shade(int width){
        return new LinearGradient(0,0,Math.max(1,width),0,
            new int[]{0x00110e0a,0xdd110e0a,0xc00b0906},new float[]{0,.22f,1},Shader.TileMode.CLAMP);
    }
}

package com.dsrnative.app;

import android.graphics.Bitmap;
import android.graphics.Color;
import android.util.Log;
import java.io.*;
import java.nio.*;
import java.nio.charset.*;
import java.util.*;
import java.util.zip.Inflater;

/** Read-only, on-demand access to installed Switch RomFS assets.
 * Formats are bounded and rejected rather than guessing unsupported textures.
 * Used only from NativeItemResolver's worker. No archive is extracted to disk. */
final class GameItemArchive {
    private static final int LIMIT=48*1024*1024;
    private final File dir;
    private final Map<Integer,Slice> index=new HashMap<>();
    private final Map<Integer,Region> regions=new HashMap<>();
    private final Map<String,String> atlasFiles=new HashMap<>();
    private final Set<String> checkedAtlases=new HashSet<>();
    private String cachedAtlasPath="";
    private byte[] cachedAtlas;
    private final Set<Integer> missingIds=new HashSet<>();
    private final Map<Integer,Long> iconRetryAfter=new HashMap<>();
    private final Map<String,byte[]> nameBundles=new HashMap<>();
    private boolean indexed,layoutLoaded;
    private String nativeNames="";
    private final List<String> nativeAtlases=new ArrayList<>();
    void setNativeTextureNames(String names){
        if(names==null||names.isEmpty()||names.equals(nativeNames))return;
        nativeNames=names;nativeAtlases.clear();iconRetryAfter.clear();
        for(String n:names.split("\\n"))if(n.matches("[A-Za-z0-9_-]{1,64}"))nativeAtlases.add(n.toLowerCase(Locale.ROOT));
        Log.i("ItemArchive","Native TPF resource names="+nativeAtlases);
    }
    private static final class Slice {final File file;final long offset;final int size;Slice(File f,long o,int s){file=f;offset=o;size=s;}}
    private static final class Region {final String texture,path;final int x,y,w,h,orientation;Region(String t,String path,int x,int y,int w,int h,int o){texture=t;this.path=path;this.x=x;this.y=y;this.w=w;this.h=h;orientation=o;}}
    GameItemArchive(File dir){this.dir=dir;}
    private static ByteBuffer le(byte[] b){return ByteBuffer.wrap(b).order(ByteOrder.LITTLE_ENDIAN);}
    private static boolean fits(long off,long count,long end){return off>=0&&count>=0&&off<=end&&count<=end-off;}
    private static String tag(byte[] b,int at,int n){return fits(at,n,b.length)?new String(b,at,n,StandardCharsets.US_ASCII):"";}
    private static String zstr(byte[] b,int at,int end,boolean wide,Charset charset){
        if(at<0||at>=end||end>b.length)return "";
        int e=at,step=wide?2:1;
        while(e+step<=end&&e-at<1024){
            if(b[e]==0&&(!wide||b[e+1]==0))return new String(b,at,e-at,charset);
            e+=step;
        }
        return "";
    }
    static int hash(String path){
        String p=path.replace('\\','/').toLowerCase(Locale.ROOT);
        if(!p.startsWith("/"))p="/"+p;
        int h=0;for(int i=0;i<p.length();i++)h=h*37+p.charAt(i);return h;
    }
    private void index(){
        if(indexed)return;indexed=true;
        for(int i=0;i<2;i++){
            File header=new File(dir,"dvdbnd"+i+".bhd5"),data=new File(dir,"dvdbnd"+i+".bdt");
            if(!header.isFile()||!data.isFile()||header.length()<32||header.length()>32*1024*1024)continue;
            try(RandomAccessFile in=new RandomAccessFile(header,"r")){
                byte[] raw=new byte[(int)in.length()];in.readFully(raw);ByteBuffer b=le(raw);
                if(!tag(raw,0,4).equals("BHD5")||(raw[4]&255)!=255||b.getInt(8)!=1)continue;
                int count=b.getInt(16);long table=b.getLong(24);
                if(count<0||count>100000||!fits(table,count*16L,raw.length))continue;
                for(int k=0;k<count;k++){
                    int p=(int)table+k*16,n=b.getInt(p);long start=b.getLong(p+8);
                    if(n<0||n>100000||!fits(start,n*16L,raw.length))continue;
                    for(int j=0;j<n&&index.size()<200000;j++){
                        int at=(int)start+j*16,h=b.getInt(at),size=b.getInt(at+4);long offset=b.getLong(at+8);
                        if(size>0&&fits(offset,size,data.length()))index.putIfAbsent(h,new Slice(data,offset,size));
                    }
                }
            }catch(IOException|RuntimeException ex){Log.w("ItemArchive","Index unavailable "+i,ex);}
        }
        Log.i("ItemArchive","RomFS index entries="+index.size());
    }
    private byte[] resource(String path){
        try{
            File local=new File(dir,path);
            if(local.isFile()&&local.length()>0&&local.length()<=LIMIT){
                try(RandomAccessFile in=new RandomAccessFile(local,"r")){byte[] b=new byte[(int)in.length()];in.readFully(b);return unpack(b);}
            }
            index();Slice slice=index.get(hash(path));
            if(slice==null||slice.size>LIMIT)return null;
            try(RandomAccessFile in=new RandomAccessFile(slice.file,"r")){
                byte[] b=new byte[slice.size];in.seek(slice.offset);in.readFully(b);return unpack(b);
            }
        }catch(IOException|RuntimeException e){return null;}
    }
    private static byte[] unpack(byte[] b){
        if(!tag(b,0,4).equals("DCX\0"))return b;
        if(b.length<76||!tag(b,40,4).equals("DFLT")||!tag(b,24,4).equals("DCS\0"))return null;
        ByteBuffer be=ByteBuffer.wrap(b).order(ByteOrder.BIG_ENDIAN);int expected=be.getInt(28),packed=be.getInt(32);
        if(expected<=0||expected>LIMIT||packed<=0||!fits(76,packed,b.length))return null;
        return inflate(b,76,packed,expected);
    }
    private static byte[] inflate(byte[] b,int start,int len,int expected){
        if(expected<=0||expected>LIMIT||!fits(start,len,b.length))return null;
        Inflater inf=new Inflater();
        try{inf.setInput(b,start,len);byte[] out=new byte[expected];int at=0;
            while(at<out.length&&!inf.finished()){int n=inf.inflate(out,at,out.length-at);if(n<=0)break;at+=n;}
            return at==expected&&inf.finished()?out:null;
        }catch(java.util.zip.DataFormatException e){return null;}finally{inf.end();}
    }
    private static String language(String lang){
        switch(lang){case "pt":return "PORTUGUESE";case "fr":return "FRENCH";case "de":return "GERMAN";case "it":return "ITALIAN";case "es":return "SPANISH";case "ru":return "RUSSIAN";case "ja":return "JAPANESE";case "ko":return "KOREAN";case "zh-CN":return "SCHINESE";case "zh-TW":return "TCHINESE";default:return "ENGLISH";}
    }
    byte[] names(String lang,String type){
        try{
            byte[] raw=nameBundles.get(lang);
            if(raw==null){
                String root="msg/"+language(lang)+"/item.msgbnd";
                raw=resource(root+".dcx");
                if(raw==null)raw=resource(root);
                if(raw==null||raw.length>16*1024*1024)return null;
                nameBundles.clear();nameBundles.put(lang,raw);
            }
            if(!tag(raw,0,4).equals("BND3")||raw.length<32||(raw[13]&255)!=0){nameBundles.remove(lang);return null;}
            int fmt=raw[12]&255;if(fmt!=0x5c&&fmt!=0x7c)return null;
            ByteBuffer b=le(raw);int n=b.getInt(16);
            if(n<0||n>4096||!fits(32,n*28L,raw.length))return null;
            for(int i=0;i<n;i++){
                int p=32+i*28,size=b.getInt(p+4);long off=b.getLong(p+8);int name=b.getInt(p+20),full=b.getInt(p+24);
                String path=zstr(raw,name,raw.length,false,Charset.forName("Shift_JIS")).replace('\\','/').toLowerCase(Locale.ROOT);
                String file=path.substring(path.lastIndexOf('/')+1);
                boolean match=ItemNameTable.matchesFile(type,file);
                if(!match||size<=0||size>8*1024*1024||!fits(off,size,raw.length))continue;
                byte[] f=Arrays.copyOfRange(raw,(int)off,(int)off+size);
                byte[] decoded=f;
                if(tag(f,0,4).equals("DCX\0"))decoded=unpack(f);
                else if(!ItemNameTable.headerValid(f)&&full>0&&full<=8*1024*1024)
                    decoded=inflate(f,0,f.length,full);
                if(ItemNameTable.headerValid(decoded)){
                    Log.i("ItemArchive","Name table "+lang+"/"+type+" = "+file);
                    return decoded;
                }
            }
        }catch(RuntimeException ex){Log.w("ItemArchive","Name bundle rejected",ex);}
        return null;
    }
    // Achievement discovery uses the same bounded local RomFS reader as item metadata.
    AchievementCatalog achievements(String lang){
        AchievementCatalog result=new AchievementCatalog();
        index();
        LinkedHashSet<String> paths=new LinkedHashSet<>();
        File eventDir=new File(dir,"event");File[] local=eventDir.listFiles();
        if(local!=null)for(File f:local){
            String n=f.getName();
            if(f.isFile()&&n.matches("(?i)[a-z0-9_]{1,64}\\.emevd(\\.dcx)?"))paths.add("event/"+n);
        }
        for(String n:new String[]{"common","common_func"})for(String ext:new String[]{".emevd",".emevd.dcx"}){
            String path="event/"+n+ext;if(index.containsKey(hash(path))||new File(dir,path).isFile())paths.add(path);
        }
        // BHD5 stores path hashes rather than filenames. Probe the DS1 map naming convention,
        // not a list of maps, events or achievement IDs. Local loose scripts are enumerated above.
        for(int a=0;a<100;a++)for(int m=0;m<100;m++){
            String stem="event/m"+(a<10?"0":"")+a+"_"+(m<10?"0":"")+m+"_00_00.emevd";
            if(index.containsKey(hash(stem)))paths.add(stem);
            if(index.containsKey(hash(stem+".dcx")))paths.add(stem+".dcx");
        }
        Set<Slice> scanned=new HashSet<>();
        result.archiveEntries=index.size();
        int visited=0;
        for(String path:paths){
            if(Thread.currentThread().isInterrupted()||visited++>=2048)break;
            byte[] raw=resource(path);if(raw==null){result.rejectedFiles++;continue;}
            Slice slice=index.get(hash(path));if(slice!=null&&!new File(dir,path).isFile())scanned.add(slice);
            result.events(raw,path);
        }
        // The earlier scanner only examined EMEVD. Dialogue state machines use a separate trophy command.
        LinkedHashSet<String> talkPaths=new LinkedHashSet<>();
        File[] localTalk=new File(dir,"script/talk").listFiles();
        if(localTalk!=null)for(File f:localTalk){
            String n=f.getName().toLowerCase(Locale.ROOT);
            if(f.isFile()&&(n.endsWith(".talkesdbnd")||n.endsWith(".talkesdbnd.dcx")||n.endsWith(".esd")||n.endsWith(".esd.dcx")))
                talkPaths.add("script/talk/"+f.getName());
        }
        for(int area=0;area<100;area++)for(int map=0;map<100;map++){
            String stem="script/talk/m"+(area<10?"0":"")+area+"_"+(map<10?"0":"")+map+"_00_00.talkesdbnd";
            if(index.containsKey(hash(stem)))talkPaths.add(stem);
            if(index.containsKey(hash(stem+".dcx")))talkPaths.add(stem+".dcx");
        }
        // Menu state machines can request awards too (bonfire, reinforcement and menus).
        for(String folder:new String[]{"script","script/menu","script/talk","menu"}){
            File[] loose=new File(dir,folder).listFiles();
            if(loose!=null)for(File f:loose){String n=f.getName().toLowerCase(Locale.ROOT);
                if(f.isFile()&&(n.endsWith(".esd")||n.endsWith(".esd.dcx")||n.endsWith(".esdbnd")||n.endsWith(".esdbnd.dcx")))talkPaths.add(folder+"/"+f.getName());
            }
        }
        int talkVisited=0;
        for(String path:talkPaths){
            if(Thread.currentThread().isInterrupted()||talkVisited++>=2048)break;
            byte[] raw=resource(path);
            Slice slice=index.get(hash(path));if(slice!=null&&!new File(dir,path).isFile())scanned.add(slice);
            if(path.toLowerCase(Locale.ROOT).endsWith(".esd")||path.toLowerCase(Locale.ROOT).endsWith(".esd.dcx"))result.talk(raw,path);
            else achievementTalk(result,raw,path);
        }
        achievementParams(result);
        scanAchievementArchive(result,scanned);
        for(String language:new LinkedHashSet<>(Arrays.asList(language(lang),"ENGLISH"))){
            if(Thread.currentThread().isInterrupted())break;
            for(String bundle:new String[]{"menu","item","achievement","trophy"}){
                String root="msg/"+language+"/"+bundle+".msgbnd";
                byte[] raw=resource(root+".dcx");if(raw==null)raw=resource(root);
                achievementText(result,raw,root);
            }
            File folder=new File(dir,"msg/"+language);File[] loose=folder.listFiles();
            if(loose!=null)for(File f:loose){
                int kind=AchievementCatalog.textKind(f.getName());
                if(kind!=0&&f.isFile())result.metadata(resource("msg/"+language+"/"+f.getName()),kind,"msg/"+language+"/"+f.getName());
            }
        }
        return result;
    }
    // BHD5 paths are hashed. Inspect decompressed prefixes of unknown entries,
    // then load only validated script containers. No reliance on map/file names.
    private void scanAchievementArchive(AchievementCatalog result,Set<Slice> scanned){
        ArrayList<Map.Entry<Integer,Slice>> ordered=new ArrayList<>(index.entrySet());
        ordered.sort((x,y)->{int f=x.getValue().file.compareTo(y.getValue().file);
            return f!=0?f:Long.compare(x.getValue().offset,y.getValue().offset);});
        RandomAccessFile in=null;File current=null;
        final int prefixLimit=64*1024, maxEntries=200000;
        final int headerLimit=512;
        final long readBudget=384L*1024*1024;
        byte[] input=new byte[prefixLimit],decoded=new byte[prefixLimit];
        long read=0;
        try{
            for(Map.Entry<Integer,Slice> e:ordered){
                if(Thread.currentThread().isInterrupted())return;
                Slice sl=e.getValue();if(scanned.contains(sl))continue;
                int n=Math.min(sl.size,headerLimit);
                if(result.archiveProbed>=maxEntries||read+n>readBudget){result.archiveLimited=true;break;}
                if(!sl.file.equals(current)){
                    if(in!=null)in.close();in=new RandomAccessFile(sl.file,"r");current=sl.file;
                }
                in.seek(sl.offset);in.readFully(input,0,n);read+=n;result.archiveProbed++;
                int size=n;byte[] prefix=input;
                if(n>=76&&tag(input,0,3).equals("DCX")){
                    if(!tag(input,40,4).equals("DFLT")||!tag(input,24,3).equals("DCS"))continue;
                    ByteBuffer header=ByteBuffer.wrap(input).order(ByteOrder.BIG_ENDIAN);
                    int expected=header.getInt(28),packed=header.getInt(32);
                    if(expected<=0||expected>LIMIT||packed<=0||!fits(76,packed,sl.size))continue;
                    // Identify compressed magic with a short read first. Only expand the
                    // prefix if it identifies a binder, not every texture/map asset.
                    Inflater inflater=new Inflater();
                    try{
                        inflater.setInput(input,76,Math.min(packed,n-76));size=0;
                        int bound=Math.min(expected,32);
                        while(size<bound&&!inflater.finished()){
                            int got=inflater.inflate(decoded,size,bound-size);if(got<=0)break;size+=got;
                        }
                        prefix=decoded;
                    }catch(java.util.zip.DataFormatException bad){continue;}finally{inflater.end();}
                }
                if(size<4)continue;
                String magic=tag(prefix,0,4);
                int kind=magic.equals("fSSL")||magic.equals("fsSL")?1:
                    magic.equals("EVD"+(char)0)?2:0;
                if(magic.equals("BND3")){
                    int extra=Math.min(sl.size,prefixLimit);
                    if(read+extra>readBudget){result.archiveLimited=true;continue;}
                    in.seek(sl.offset);in.readFully(input,0,extra);read+=extra;
                    size=extra;prefix=input;
                    if(extra>=76&&tag(input,0,3).equals("DCX")){
                        ByteBuffer hdr=ByteBuffer.wrap(input).order(ByteOrder.BIG_ENDIAN);
                        int packed=hdr.getInt(32),expected=hdr.getInt(28);
                        Inflater inf=new Inflater();
                        try{inf.setInput(input,76,Math.min(packed,extra-76));size=0;
                            int bound=Math.min(expected,decoded.length);
                            while(size<bound&&!inf.finished()){int got=inf.inflate(decoded,size,bound-size);if(got<=0)break;size+=got;}
                            prefix=decoded;
                        }catch(java.util.zip.DataFormatException invalid){continue;}finally{inf.end();}
                    }
                    kind=scriptBinderKind(prefix,size);
                }
                if(kind==0)continue;
                result.archiveCandidates++;
                if(sl.size>LIMIT||read+sl.size>readBudget){result.archiveLimited=true;continue;}
                byte[] raw=new byte[sl.size];in.seek(sl.offset);in.readFully(raw);read+=sl.size;
                raw=unpack(raw);String source=String.format(Locale.ROOT,"archive/%08x",e.getKey());
                if(raw==null){result.archiveRejected++;continue;}
                if(kind==1)result.talk(raw,source);
                else if(kind==2)result.events(raw,source);
                else achievementTalk(result,raw,source);
            }
        }catch(IOException|RuntimeException ex){result.archiveRejected++;Log.w("ItemArchive","Achievement archive discovery interrupted",ex);}
        finally{if(in!=null)try{in.close();}catch(IOException ignored){}}
    }
    private static int scriptBinderKind(byte[] raw,int length){
        if(length<32||!tag(raw,0,4).equals("BND3")||raw[13]!=0)return 0;
        int fmt=raw[12]&255;if(fmt!=0x5c&&fmt!=0x7c)return 0;
        ByteBuffer b=le(raw);int count=b.getInt(16);
        if(count<1||count>4096||!fits(32,28L*count,length))return 0;
        for(int i=0;i<count;i++){
            int p=32+28*i,name=b.getInt(p+20);
            String member=zstr(raw,name,length,false,Charset.forName("Shift_JIS")).toLowerCase(Locale.ROOT);
            if(member.endsWith(".esd")||member.endsWith(".esd.dcx")||
                member.endsWith(".emevd")||member.endsWith(".emevd.dcx"))return 3;
        }
        return 0;
    }
    private void achievementTalk(AchievementCatalog result,byte[] raw,String root){
        if(raw==null||raw.length<32||!tag(raw,0,4).equals("BND3")||raw[13]!=0){result.rejectedEsd++;return;}
        int fmt=raw[12]&255;if(fmt!=0x5c&&fmt!=0x7c){result.rejectedEsd++;return;}
        ByteBuffer b=le(raw);int count=b.getInt(16);
        if(count<0||count>4096||!fits(32,28L*count,raw.length)){result.rejectedEsd++;return;}
        for(int i=0;i<count;i++){
            if(Thread.currentThread().isInterrupted())return;
            int p=32+i*28,size=b.getInt(p+4),name=b.getInt(p+20),full=b.getInt(p+24);long off=b.getLong(p+8);
            String member=zstr(raw,name,raw.length,false,Charset.forName("Shift_JIS")).replace((char)92,'/');
            String lower=member.toLowerCase(Locale.ROOT);
            boolean event=lower.endsWith(".emevd")||lower.endsWith(".emevd.dcx");
            if(!event&&!lower.endsWith(".esd")&&!lower.endsWith(".esd.dcx"))continue;
            if(size<=0||size>8*1024*1024||!fits(off,size,raw.length)){result.rejectedEsd++;continue;}
            byte[] esd=Arrays.copyOfRange(raw,(int)off,(int)off+size);
            if(tag(esd,0,3).equals("DCX"))esd=unpack(esd);
            else if(!tag(esd,0,3).equals("EVD")&&!tag(esd,0,4).equals("fSSL")&&!tag(esd,0,4).equals("fsSL")&&full>0&&full<=8*1024*1024)
                esd=inflate(esd,0,esd.length,full);
            if(event){if(esd==null)result.rejectedFiles++;else result.events(esd,root+"/"+member);}
            else result.talk(esd,root+"/"+member);
        }
    }
    private void achievementParams(AchievementCatalog result){
        byte[] raw=resource("param/gameparam/gameparam.parambnd.dcx");
        if(raw==null)raw=resource("param/gameparam/gameparam.parambnd");
        if(raw==null||raw.length<32||raw.length>LIMIT||!tag(raw,0,4).equals("BND3")||raw[13]!=0){result.paramRejected++;return;}
        int fmt=raw[12]&255;if(fmt!=0x5c&&fmt!=0x7c){result.paramRejected++;return;}
        ByteBuffer p=le(raw);int n=p.getInt(16);
        if(n<1||n>4096||!fits(32,28L*n,raw.length)){result.paramRejected++;return;}
        for(int i=0;i<n;i++){
            if(Thread.currentThread().isInterrupted())return;
            int at=32+28*i,size=p.getInt(at+4),name=p.getInt(at+20),full=p.getInt(at+24);long off=p.getLong(at+8);
            String member=zstr(raw,name,raw.length,false,Charset.forName("Shift_JIS")).replace((char)92,'/');
            String file=member.substring(member.lastIndexOf('/')+1).toLowerCase(Locale.ROOT),type;
            switch(file){
                case "equipparamweapon.param":type="EQUIP_PARAM_WEAPON_ST";break;
                case "equipparamgoods.param":type="EQUIP_PARAM_GOODS_ST";break;
                case "equipparamaccessory.param":type="EQUIP_PARAM_ACCESSORY_ST";break;
                default:continue;
            }
            if(size<=0||size>8*1024*1024||!fits(off,size,raw.length)){result.paramRejected++;continue;}
            byte[] data=Arrays.copyOfRange(raw,(int)off,(int)off+size);
            if(tag(data,0,3).equals("DCX"))data=unpack(data);
            else if(!paramType(data,type)&&full>0&&full<=8*1024*1024)data=inflate(data,0,data.length,full);
            if(!paramType(data,type)){result.paramRejected++;continue;}
            result.equipment(data,type,file);
        }
    }
    private void achievementText(AchievementCatalog result,byte[] raw,String root){
        if(raw==null||raw.length<32||!tag(raw,0,4).equals("BND3")||raw[13]!=0)return;
        int fmt=raw[12]&255;if(fmt!=0x5c&&fmt!=0x7c)return;
        ByteBuffer b=le(raw);int count=b.getInt(16);
        if(count<0||count>4096||!fits(32,28L*count,raw.length))return;
        result.messageBundles++;
        for(int i=0;i<count;i++){
            int p=32+i*28,size=b.getInt(p+4),name=b.getInt(p+20),full=b.getInt(p+24);long off=b.getLong(p+8);
            String member=zstr(raw,name,raw.length,false,Charset.forName("Shift_JIS")).replace((char)92,'/');
            if(member.toLowerCase(Locale.ROOT).endsWith(".fmg"))result.messageMembers++;
            int kind=AchievementCatalog.textKind(member.substring(member.lastIndexOf('/')+1));
            if(kind==0||size<=0||size>8*1024*1024||!fits(off,size,raw.length))continue;
            byte[] text=Arrays.copyOfRange(raw,(int)off,(int)off+size);
            if(tag(text,0,4).equals("DCX\0"))text=unpack(text);
            else if(!ItemNameTable.headerValid(text)&&full>0&&full<=8*1024*1024)text=inflate(text,0,text.length,full);
            result.metadata(text,kind,root+"/"+member);
        }
    }
    private static final class Block{final int start,size,count;Block(int s,int z,int n){start=s;size=z;count=n;}}
    private void layout(){
        if(layoutLoaded)return;layoutLoaded=true;
        byte[] raw=resource("menu/menu.drb");if(raw==null)raw=resource("menu/menu.drb.dcx");
        if(raw==null||!tag(raw,0,4).equals("DRB\0")){Log.w("ItemArchive","DRB missing or unsupported: "+(raw==null?"not found":tag(raw,0,4)));return;}
        try{
            ByteBuffer b=le(raw);Map<String,Block> blocks=new HashMap<>();
            for(int p=0;p+16<=raw.length;){
                String key=tag(raw,p,4);int size=b.getInt(p+4),count=b.getInt(p+8);
                if(size<0||!fits(p+16,size,raw.length))return;
                blocks.put(key,new Block(p+16,size,count));p+=16+size;
                if(key.equals("END\0"))break;
            }
            Block str=blocks.get("STR\0"),tex=blocks.get("TEXI"),shap=blocks.get("SHAP"),shpr=blocks.get("SHPR"),dlgo=blocks.get("DLGO");
            if(str==null||tex==null||shap==null||shpr==null||dlgo==null||
                tex.count<=0||tex.count>4096||tex.count*8L>tex.size||
                shap.count<0||shap.count>100000||shap.count*8L>shap.size||
                dlgo.count<0||dlgo.count>100000||dlgo.count*32L>dlgo.size)return;
            int stride=textureStride(raw,b,str,tex);
            if(stride==0){Log.w("ItemArchive","TEXI layout unsupported count="+tex.count+" size="+tex.size);return;}
            int found=0,bad=0;
            TreeSet<Integer> offsets=new TreeSet<>();
            for(int i=0;i<shap.count;i++)offsets.add(b.getInt(shap.start+i*8+4));
            for(int i=0;i<dlgo.count;i++){
                int p=dlgo.start+i*32;String name=str(raw,str,b.getInt(p));
                if(!name.matches("EquIcon_[0-9]{1,6}"))continue;
                found++;
                int id=Integer.parseInt(name.substring(8)),s=b.getInt(p+4);
                if(!fits(s,8,shap.size)||s%8!=0||!str(raw,str,b.getInt(shap.start+s)).equals("Sprite"))continue;
                int off=b.getInt(shap.start+s+4);Integer next=offsets.higher(off);int span=(next==null?shpr.size:next)-off;
                // Remastered uses a 16-byte base; PTDE uses 8. Allow padding at record ends.
                Region region=null;
                if(span>=36)region=sprite(raw,b,str,tex,stride,shpr,off,16,span);
                if(region==null&&span>=28&&span<36)region=sprite(raw,b,str,tex,stride,shpr,off,8,span);
                if(region!=null)regions.put(id,region);else bad++;
            }
            Log.i("ItemArchive","DRB icon regions="+regions.size()+" found="+found+" rejected="+bad+" TEXI stride="+stride);
        }catch(RuntimeException e){regions.clear();Log.w("ItemArchive","DRB rejected",e);}
    }
    private static int textureStride(byte[] raw,ByteBuffer b,Block str,Block tex){
        for(int stride:new int[]{16,8}){
            if(tex.count*stride>tex.size||tex.size-tex.count*stride>=16)continue;
            boolean valid=true;
            for(int i=0;i<tex.count;i++){
                int p=tex.start+i*stride;
                if(str(raw,str,b.getInt(p)).isEmpty()){valid=false;break;}
                if(stride==16&&(b.getInt(p+8)!=0||b.getInt(p+12)!=0)){valid=false;break;}
            }
            if(valid)return stride;
        }
        return 0;
    }
    private static Region sprite(byte[] raw,ByteBuffer b,Block str,Block tex,int stride,Block shpr,int off,int base,int span){
        if(span<base+20||!fits(off,base+20,shpr.size))return null;
        int p=shpr.start+off+base;
        int x=b.getShort(p),y=b.getShort(p+2),right=b.getShort(p+4),bottom=b.getShort(p+6),t=b.getShort(p+8),orient=raw[p+10]&255;
        if(t<0||t>=tex.count||x<0||y<0||right<=x||bottom<=y||right-x>512||bottom-y>512||orient>3)return null;
        int tp=tex.start+t*stride;
        String texture=str(raw,str,b.getInt(tp)),path=str(raw,str,b.getInt(tp+4));
        return texture.isEmpty()?null:new Region(texture,path,x,y,right-x,bottom-y,orient);
    }
    private static String str(byte[] raw,Block block,int off){
        return off>=0&&off<block.size&&off%2==0?zstr(raw,block.start+off,block.start+block.size,true,StandardCharsets.UTF_16LE):"";
    }
    private static String textureKey(String value){
        String s=value.replace('\\','/').toLowerCase(Locale.ROOT);
        s=s.substring(s.lastIndexOf('/')+1);
        if(s.endsWith(".dds")||s.endsWith(".tga")||s.endsWith(".png"))s=s.substring(0,s.length()-4);
        return s;
    }
    private boolean exists(String path){index();return new File(dir,path).isFile()||index.containsKey(hash(path));}
    private List<String> atlasPaths(Region region){
        LinkedHashSet<String> paths=new LinkedHashSet<>();
        String path=region.path.replace('\\','/').toLowerCase(Locale.ROOT);
        int menu=path.lastIndexOf("/menu/");
        if(menu>=0)path=path.substring(menu+1);
        if(path.startsWith("menu/")&&path.matches("menu/[a-z0-9_.-]+\\.tpf(\\.dcx)?")){
            paths.add(path);paths.add(path.endsWith(".dcx")?path.substring(0,path.length()-4):path+".dcx");
        }
        // The DRB may identify the texture but not the TPF container.
        // Probe its actual basename in the known menu mounts, even without JNI hints.
        for(String value:new String[]{region.texture,region.path}){
            String n=textureKey(value);
            if(n.endsWith(".tpf.dcx"))n=n.substring(0,n.length()-8);
            else if(n.endsWith(".tpf"))n=n.substring(0,n.length()-4);
            if(!n.matches("[a-z0-9_-]{1,64}"))continue;
            for(String prefix:new String[]{"menutexture/","menu/","menu/texture/","menu/menutexture/","menu/tex/",""}){
                paths.add(prefix+n+".tpf");paths.add(prefix+n+".tpf.dcx");
            }
        }
        // Prefer the resource basenames read from the Switch executable itself.
        for(String n:nativeAtlases)for(String prefix:new String[]{"menutexture/","menu/","menu/texture/","menu/menutexture/","menu/tex/",""}){
            paths.add(prefix+n+".tpf");paths.add(prefix+n+".tpf.dcx");
        }
        // Legacy numbered TPF paths remain a fallback for extracted layouts.
        for(int i=0;i<64;i++)for(String n:new String[]{Integer.toString(i),String.format(Locale.ROOT,"%02d",i)}){
            paths.add("menu/menu_"+n+".tpf.dcx");paths.add("menu/menu_"+n+".tpf");
        }
        paths.add("menu/menu.tpf.dcx");paths.add("menu/menu.tpf");
        ArrayList<String> found=new ArrayList<>();for(String p:paths)if(exists(p))found.add(p);
        return found;
    }
    // Independent icon-only lookup from the local GameParam bundle. No FMG changes.
    private final Map<Integer,Integer> paramIcons=new HashMap<>();
    private boolean paramIconsLoaded;
    int paramIcon(int code){
        if(!paramIconsLoaded){paramIconsLoaded=true;loadParamIcons();}
        int cat=code&0xf0000000,id=code&0x0fffffff;
        Integer exact=paramIcons.get(code);
        if(exact!=null)return exact;
        if(cat==0||cat==0x10000000){
            Integer base=paramIcons.get(cat|(id-id%100));
            if(base!=null)return base;
        }
        return -1;
    }
    private void loadParamIcons(){
        try{
            byte[] raw=resource("param/gameparam/gameparam.parambnd.dcx");
            if(raw==null)raw=resource("param/gameparam/gameparam.parambnd");
            if(raw==null||raw.length<32||raw.length>16*1024*1024||!tag(raw,0,4).equals("BND3")||
                raw[13]!=0)return;
            int format=raw[12]&255;if(format!=0x5c&&format!=0x7c)return;
            ByteBuffer b=le(raw);int count=b.getInt(16);
            if(count<1||count>4096||!fits(32,count*28L,raw.length))return;
            for(int i=0;i<count;i++){
                int p=32+i*28,size=b.getInt(p+4),name=b.getInt(p+20),full=b.getInt(p+24);
                long off=b.getLong(p+8);
                String path=zstr(raw,name,raw.length,false,Charset.forName("Shift_JIS")).replace('\\','/').toLowerCase(Locale.ROOT);
                String file=path.substring(path.lastIndexOf('/')+1);
                int cat,field,second=-1;String type;
                switch(file){
                    case "equipparamgoods.param":cat=0x40000000;field=0x2c;type="EQUIP_PARAM_GOODS_ST";break;
                    case "equipparamweapon.param":cat=0;field=0xba;type="EQUIP_PARAM_WEAPON_ST";break;
                    case "equipparamprotector.param":cat=0x10000000;field=0xa2;second=0xa4;type="EQUIP_PARAM_PROTECTOR_ST";break;
                    case "equipparamaccessory.param":cat=0x20000000;field=0x22;type="EQUIP_PARAM_ACCESSORY_ST";break;
                    default:continue;
                }
                if(size<=0||size>8*1024*1024||!fits(off,size,raw.length))continue;
                byte[] param=Arrays.copyOfRange(raw,(int)off,(int)off+size);
                if(tag(param,0,4).equals("DCX\0"))param=unpack(param);
                else if(!paramType(param,type)&&full>0&&full<=8*1024*1024)param=inflate(param,0,param.length,full);
                if(!paramType(param,type))continue;
                readIconRows(param,cat,field,second);
            }
            Log.i("ItemArchive","Local PARAM icon IDs="+paramIcons.size());
        }catch(RuntimeException ex){Log.w("ItemArchive","Local icon PARAM rejected",ex);}
    }
    private static boolean paramType(byte[] raw,String type){
        return raw!=null&&raw.length>=48&&zstr(raw,12,44,false,StandardCharsets.US_ASCII).equals(type);
    }
    private void readIconRows(byte[] raw,int cat,int field,int second){
        ByteBuffer b=le(raw);int count=b.getShort(10)&65535;
        if(count==0||count>16000||!fits(48,count*12L,raw.length))return;
        int tableEnd=48+count*12,strings=b.getInt(0);
        if(strings<tableEnd||strings>raw.length)return;
        TreeSet<Integer> offsets=new TreeSet<>();
        for(int i=0;i<count;i++){
            int off=b.getInt(48+i*12+4);
            if(off>=tableEnd&&off<strings)offsets.add(off);
        }
        int maxField=Math.max(field,second)+2;
        for(int i=0;i<count&&paramIcons.size()<32000;i++){
            int pos=48+i*12,id=b.getInt(pos),off=b.getInt(pos+4);
            if(id<0||id>0x0fffffff||!offsets.contains(off))continue;
            Integer next=offsets.higher(off);int end=next==null?strings:next;
            if(!fits(off,maxField,end))continue;
            int icon=b.getShort(off+field)&65535;
            // Different male/female artwork must use the game's live selection instead.
            if(second>=0&&(b.getShort(off+second)&65535)!=icon)continue;
            if(icon==65535)continue;
            paramIcons.put(cat|id,icon);
        }
    }
    // Original NpcParam row labels are a secondary source when the localized
    // game FMG does not contain a display name. The data stays on-device.
    Map<Integer,EntityLabMetadata.Npc> npcParamMetadata(){
        Map<Integer,EntityLabMetadata.Npc> names=new HashMap<>();
        try{
            byte[] raw=resource("param/gameparam/gameparam.parambnd.dcx");
            if(raw==null)raw=resource("param/gameparam/gameparam.parambnd");
            if(raw==null||raw.length<32||raw.length>16*1024*1024||!tag(raw,0,4).equals("BND3")||raw[13]!=0)return names;
            int format=raw[12]&255;if(format!=0x5c&&format!=0x7c)return names;
            ByteBuffer b=le(raw);int count=b.getInt(16);
            if(count<1||count>4096||!fits(32,count*28L,raw.length))return names;
            for(int i=0;i<count;i++){
                int p=32+i*28,size=b.getInt(p+4),name=b.getInt(p+20),full=b.getInt(p+24);
                long off=b.getLong(p+8);
                String path=zstr(raw,name,raw.length,false,Charset.forName("Shift_JIS")).replace((char)92,'/').toLowerCase(Locale.ROOT);
                if(!path.substring(path.lastIndexOf('/')+1).equals("npcparam.param")||size<1||size>8*1024*1024||!fits(off,size,raw.length))continue;
                byte[] param=Arrays.copyOfRange(raw,(int)off,(int)off+size);
                if(tag(param,0,4).equals("DCX\0"))param=unpack(param);
                else if(!paramType(param,"NPC_PARAM_ST")&&full>0&&full<=8*1024*1024)param=inflate(param,0,param.length,full);
                if(!paramType(param,"NPC_PARAM_ST"))continue;
                ByteBuffer rows=le(param);int n=rows.getShort(10)&65535,strings=rows.getInt(0);
                if(n<1||n>16000||!fits(48,n*12L,param.length)||strings<48+n*12||strings>param.length)continue;
                int endRows=48+n*12;
                TreeSet<Integer> offsets=new TreeSet<>();
                for(int j=0;j<n;j++){
                    int at=rows.getInt(48+j*12+4);
                    if(at>=endRows&&at<strings)offsets.add(at);
                }
                boolean wide=(param[0x2e]&1)!=0;
                Charset encoding=wide?StandardCharsets.UTF_16LE:Charset.forName("Shift_JIS");
                for(int j=0;j<n;j++){
                    int at=48+j*12,id=rows.getInt(at),data=rows.getInt(at+4),label=rows.getInt(at+8);
                    if(id<0||!offsets.contains(data))continue;
                    Integer next=offsets.higher(data);int end=next==null?strings:next;
                    if(!fits(data,0x12f,end))continue;
                    int nameId=rows.getInt(data+8),npcType=param[data+0x12e]&255;
                    if(npcType>5)npcType=-1;
                    String value="";
                    if(label>=strings&&label<param.length&&(!wide||(label&1)==0)){
                        value=zstr(param,label,param.length,wide,encoding).replaceAll("[\\p{Cntrl}]"," ").trim();
                        if(value.length()>128||value.indexOf('\uFFFD')>=0)value="";
                    }
                    int noRespawn=fits(data,0x149,end)?((param[data+0x148]&2)!=0?1:0):-1;
                    names.putIfAbsent(id,new EntityLabMetadata.Npc(nameId,npcType,noRespawn,value));
                }
                break;
            }
        }catch(RuntimeException e){Log.w("EntityLab","Local NPC PARAM labels unavailable",e);}
        return names;
    }
    EntityLabMetadata entityLabMetadata(String lang){
        EntityLabMetadata result=new EntityLabMetadata();
        result.params.putAll(npcParamMetadata());
        // Installed FMG, not embedded text. Prefer requested language over English.
        if(!"en-US".equals(lang)&&!"en".equals(lang))result.names.putAll(ItemNameTable.decode(names("en-US","npc")));
        result.names.putAll(ItemNameTable.decode(names(lang,"npc")));
        index();
        Map<Integer,String> maps=new LinkedHashMap<>();
        File[] loose=new File(dir,"event").listFiles();
        if(loose!=null)for(File f:loose){
            String n=f.getName();
            if(!f.isFile()||!n.matches("(?i)m[0-9]{2}_[0-9]{2}_[0-9]{2}_[0-9]{2}\\.emevd(\\.dcx)?"))continue;
            try{
                int id=(Integer.parseInt(n.substring(1,3))<<24)|(Integer.parseInt(n.substring(4,6))<<16)|
                       (Integer.parseInt(n.substring(7,9))<<8)|Integer.parseInt(n.substring(10,12));
                maps.putIfAbsent(id,"event/"+n);
            }catch(NumberFormatException ignored){}
        }
        for(int a=1;a<100;a++)for(int m=0;m<100;m++){
            int id=(a<<24)|(m<<16);
            if(maps.containsKey(id))continue;
            String path="event/m"+(a<10?"0":"")+a+"_"+(m<10?"0":"")+m+"_00_00.emevd";
            if(index.containsKey(hash(path+".dcx")))maps.put(id,path+".dcx");
            else if(index.containsKey(hash(path)))maps.put(id,path);
        }
        int budget=512;
        for(Map.Entry<Integer,String> map:maps.entrySet()){
            if(--budget<0||Thread.currentThread().isInterrupted())break;
            byte[] data=resource(map.getValue());
            for(Map.Entry<Integer,Integer> bar:EntityLabMetadata.readBossBars(data).entrySet())
                result.bossBars.merge(EntityLabMetadata.key(map.getKey(),bar.getKey()),bar.getValue(),(a,b)->a.equals(b)?a:0);
        }
        return result;
    }
    // Switch retail icon sheets (dvdbnd1 path hashes, independently documented).
    // No texture assets are embedded; the bytes always come from the installed game.
    private static final int[] ICON_PACKS={0x505A064C,0xC09F3EEF};
    private static final String[] SHEETS={"Icon00","Icon01","Icon10","Icon11","Icon12","Icon20","Icon21","Icon30","Icon40"};
    private static final int[] FIRST={0,132,1000,1132,1264,2000,2132,3000,4000};
    private static final int[] CAPACITY={132,132,132,132,132,132,132,132,132};
    // At most 1188 original 64x64 thumbnails (about 19 MiB of pixels).
    // Confined to the same resolver worker as the existing archive decoder.
    private final android.util.LruCache<Integer,Bitmap> warmIcons=new android.util.LruCache<>(1200);
    private static final int WARM_TOTAL=SHEETS.length*132;
    static int warmPackCount(){return ICON_PACKS.length;}
    // One small batch at a time so actual pickups can run between warm-up batches.
    // Returns the next cursor, or -1 when the pack is finished/unavailable.
    int warmIconBatch(int packIndex,int cursor){
        if(packIndex<0||packIndex>=ICON_PACKS.length||cursor<0||cursor>=WARM_TOTAL||
            Thread.currentThread().isInterrupted())return -1;
        try{
            layout();
            int hash=ICON_PACKS[packIndex];byte[] raw=iconPack(hash);
            if(raw==null)return -1;
            int end=Math.min(WARM_TOTAL,cursor+24);
            for(int pos=cursor;pos<end&&!Thread.currentThread().isInterrupted();pos++){
                int i=pos/132,cell=pos%132,id=FIRST[i]+cell;
                if(cell>=CAPACITY[i]||warmIcons.get(id)!=null)continue;
                Region exact=regions.get(id);
                Region grid=new Region(SHEETS[i],"",cell%12*164,cell/12*184,164,184,0);
                Bitmap icon=atlasBytes(raw,"switch:"+Integer.toHexString(hash),exact==null?grid:exact);
                if(icon!=null)warmIcons.put(id,icon);
            }
            if(end>=WARM_TOTAL){
                Log.i("ItemArchive","Warm icon pack "+packIndex+" cached="+warmIcons.size());
                return -1;
            }
            return end;
        }catch(RuntimeException ex){Log.w("ItemArchive","Icon warm-up skipped",ex);return -1;}
    }
    void warmMetadata(){
        index();layout();
        if(!paramIconsLoaded){paramIconsLoaded=true;loadParamIcons();}
    }
    private byte[] iconPack(int hash){
        index();Slice slice=index.get(hash);
        if(slice==null||slice.size>LIMIT||!slice.file.getName().equals("dvdbnd1.bdt"))return null;
        String key="switch-icon:"+Integer.toHexString(hash);
        if(key.equals(cachedAtlasPath))return cachedAtlas;
        cachedAtlas=null;cachedAtlasPath="";
        try(RandomAccessFile in=new RandomAccessFile(slice.file,"r")){
            byte[] packed=new byte[slice.size];in.seek(slice.offset);in.readFully(packed);
            byte[] raw=unpack(packed);
            if(raw!=null&&raw.length<=LIMIT&&tag(raw,0,4).equals("TPF\0")){
                cachedAtlas=raw;cachedAtlasPath=key;return raw;
            }
        }catch(IOException|RuntimeException ex){Log.w("ItemArchive","Switch icon pack unreadable",ex);}
        return null;
    }
    private Bitmap switchIcon(int id,Region exact){
        for(int i=0;i<SHEETS.length;i++){
            int cell=id-FIRST[i];if(cell<0||cell>=CAPACITY[i])continue;
            Region grid=new Region(SHEETS[i],"",cell%12*164,cell/12*184,164,184,0);
            Region selected=exact==null?grid:exact;
            for(int hash:ICON_PACKS){
                byte[] raw=iconPack(hash);if(raw==null)continue;
                Bitmap b=atlasBytes(raw,"switch:"+Integer.toHexString(hash),selected);
                if(b!=null){Log.i("ItemArchive","Switch original icon="+id+" atlas="+selected.texture);return b;}
            }
            return null;
        }
        return null;
    }
    Bitmap icon(int id){
        Bitmap warmed=warmIcons.get(id);if(warmed!=null)return warmed;
        try{
            layout();Region region=regions.get(id);
            String key=region==null?"":textureKey(region.texture);
            long now=android.os.SystemClock.elapsedRealtime();
            Long retry=iconRetryAfter.get(id);
            if(retry!=null&&now<retry)return null;
            iconRetryAfter.remove(id);
            Bitmap original=switchIcon(id,region);if(original!=null){warmIcons.put(id,original);return original;}
            if(region==null){
                if(missingIds.size()<256&&missingIds.add(id))Log.w("ItemArchive","No original Switch icon or DRB region for "+id+" indexed="+regions.size());
                if(iconRetryAfter.size()>=256)iconRetryAfter.clear();iconRetryAfter.put(id,now+10000L);return null;
            }
            String hint=atlasFiles.get(key);
            if(hint!=null){Bitmap b=atlas(hint,region);if(b!=null)return b;}
            List<String> paths=atlasPaths(region);
            for(String p:paths){
                if(p.equals(hint))continue;
                Bitmap b=atlas(p,region);if(b!=null){atlasFiles.put(key,p);Log.i("ItemArchive","Original icon "+id+" texture="+key+" file="+p);return b;}
            }
            if(iconRetryAfter.size()>=256)iconRetryAfter.clear();
            iconRetryAfter.put(id,now+10000L);Log.w("ItemArchive","No supported texture atlas for "+key+" icon="+id+" paths="+paths+" region="+region.x+","+region.y+","+region.w+","+region.h+" source="+region.path);
        }catch(RuntimeException e){Log.w("ItemArchive","Icon rejected "+id,e);}
        return null;
    }
    private Bitmap atlas(String path,Region region){
        byte[] raw;
        if(path.equals(cachedAtlasPath))raw=cachedAtlas;
        else{
            cachedAtlas=null;cachedAtlasPath="";
            raw=resource(path);
            if(raw!=null&&raw.length<=24*1024*1024){cachedAtlas=raw;cachedAtlasPath=path;}
        }
        return atlasBytes(raw,path,region);
    }
    private Bitmap atlasBytes(byte[] raw,String path,Region region){
        boolean log=checkedAtlases.add(path);
        if(raw==null||!tag(raw,0,4).equals("TPF\0")||raw.length<36){
            if(log)Log.w("ItemArchive","TPF unavailable "+path+" magic="+(raw==null?"null":tag(raw,0,4)));
            return null;
        }
        ByteBuffer b=le(raw);int n=b.getInt(8),platform=raw[12]&255,encoding=raw[14]&255;
        if((platform!=0&&platform!=4&&platform!=67)||n<=0||n>4096||encoding>2){if(log)Log.w("ItemArchive","TPF header unsupported "+path+" platform="+platform+" count="+n);return null;}
        if(log)Log.i("ItemArchive","TPF "+path+" count="+n+" platform="+platform+" encoding="+encoding);
        int stride=raw[13]==0?16:20,p=16;
        for(int i=0;i<n;i++){
            if(!fits(p,stride,raw.length))return null;
            int off=b.getInt(p),size=b.getInt(p+4),flags=raw[p+11]&255,name=b.getInt(p+12),extra=stride==20?b.getInt(p+16):0;
            if(!fits(off,size,raw.length)||name<0||name>=raw.length||(extra!=0&&extra!=1))return null;
            String t=zstr(raw,name,raw.length,encoding==1,encoding==1?StandardCharsets.UTF_16LE:Charset.forName("Shift_JIS"));
            if(textureKey(t).equals(textureKey(region.texture))||(!region.path.isEmpty()&&textureKey(t).equals(textureKey(region.path)))){
                Bitmap out=null;
                if(tag(raw,off,4).equals("DFvN"))out=decodeSwitch(raw,off,size,raw[p+8]&255,region);
                else if(flags<=1||flags==128)out=decodeDDS(raw,off,size,region);
                else if(flags==2||flags==3){
                    byte[] un=unpack(Arrays.copyOfRange(raw,off,off+size));
                    if(un!=null)out=decodeDDS(un,0,un.length,region);
                }
                if(out!=null)return out;
                Log.w("ItemArchive","Texture matched but decode rejected "+t+" file="+path+" flags="+flags+" magic="+tag(raw,off,4)+" format="+tag(raw,off+84,4)+" bytes="+size);
            }
            p+=stride;
            if(extra==1){
                if(!fits(p,8,raw.length))return null;
                int len=b.getInt(p+4);
                if(len<0||len%4!=0||!fits(p+8,len,raw.length))return null;
                p+=8+len;
            }
        }
        return null;
    }
    // Decode NVN block-linear BC1/BC3, reading only blocks intersecting the icon.
    private static Bitmap decodeSwitch(byte[] raw,int off,int size,int format,Region r){
        if(size<0x200||!fits(off,size,raw.length)||!tag(raw,off,4).equals("DFvN"))return null;
        ByteBuffer b=le(raw);
        int w=b.getInt(off+0x40),h=b.getInt(off+0x44),depth=b.getInt(off+0x48),imageSize=b.getInt(off+0x58);
        if(w<=0||h<=0||w>8192||h>8192||depth!=1||imageSize<=0||!fits(0x200,imageSize,size)||
            !fits(r.x,r.w,w)||!fits(r.y,r.h,h))return null;
        int kind=(format==0||format==1)?1:(format==3||format==5)?3:0;
        if(kind==0)return null;
        int bw=(w+3)/4,bh=(h+3)/4,blockHeight=1;
        while(blockHeight<16&&blockHeight*8<bh)blockHeight*=2;
        int bytes=kind==1?8:16;
        long pitchGobs=((long)bw*bytes+63)/64;
        long topBytes=pitchGobs*((bh+8L*blockHeight-1)/(8L*blockHeight))*512L*blockHeight;
        if(topBytes>imageSize)return null;
        return decodeBC(raw,off+0x200,imageSize,bw,kind,blockHeight,r);
    }
    private static long blockOffset(int bx,int by,int bw,int bytes,int blockHeight){
        if(blockHeight==0)return ((long)by*bw+bx)*bytes;
        long x=(long)bx*bytes,pitchGobs=((long)bw*bytes+63)/64;
        long tileRow=by/(8L*blockHeight),tileColumn=x/64;
        long base=(tileRow*pitchGobs+tileColumn)*512L*blockHeight+((by/8)%blockHeight)*512L;
        return base+((x%64)/32)*256+((by%8)/2)*64+((x%32)/16)*32+(by%2)*16+x%16;
    }
    // Decode only the requested rectangle (no full-atlas Bitmap allocation).
    private static Bitmap decodeDDS(byte[] raw,int off,int size,Region r){
        if(size<128||!tag(raw,off,4).equals("DDS "))return null;
        ByteBuffer b=le(raw);if(b.getInt(off+4)!=124)return null;
        int h=b.getInt(off+12),w=b.getInt(off+16),pf=b.getInt(off+76);
        if(pf!=32||w<=0||h<=0||w>8192||h>8192||!fits(r.x,r.w,w)||!fits(r.y,r.h,h))return null;
        String cc=tag(raw,off+84,4);int start=off+128,kind=cc.equals("DXT1")?1:cc.equals("DXT3")?2:cc.equals("DXT5")?3:0;
        if(cc.equals("DX10")&&size>=148){int fmt=b.getInt(off+128);start+=20;
            if(fmt==71||fmt==72)kind=1;else if(fmt==74||fmt==75)kind=2;else if(fmt==77||fmt==78)kind=3;else return null;
        }
        if(kind==0){
            int rgbBits=b.getInt(off+88),flags=b.getInt(off+80);
            if((flags&0x40)!=0&&(rgbBits==24||rgbBits==32)){
                int pitch=(b.getInt(off+8)&8)!=0?b.getInt(off+20):w*(rgbBits/8);
                if(pitch<w*(rgbBits/8)||!fits(start-off,(long)pitch*h,size))return null;
                int[] pixels=new int[r.w*r.h];
                int rm=b.getInt(off+92),gm=b.getInt(off+96),bm=b.getInt(off+100),am=b.getInt(off+104);
                if(rm==0||gm==0||bm==0)return null;
                for(int y=0;y<r.h;y++)for(int x=0;x<r.w;x++){
                    int at=start+(r.y+y)*pitch+(r.x+x)*(rgbBits/8),v=0;
                    for(int k=0;k<rgbBits/8;k++)v|=(raw[at+k]&255)<<(8*k);
                    pixels[y*r.w+x]=Color.argb(am==0?255:channel(v,am),channel(v,rm),channel(v,gm),channel(v,bm));
                }
                return finish(pixels,r);
            }
            return null;
        }
        int bytes=kind==1?8:16,bw=(w+3)/4,bh=(h+3)/4;
        if(!fits(start-off,(long)bw*bh*bytes,size))return null;
        return decodeBC(raw,start,size-(start-off),bw,kind,0,r);
    }
    private static Bitmap decodeBC(byte[] raw,int start,int size,int bw,int kind,int blockHeight,Region r){
        int bytes=kind==1?8:16;ByteBuffer b=le(raw);
        int[] pixels=new int[r.w*r.h],colors=new int[4],alpha=new int[8];
        for(int by=r.y/4;by<=(r.y+r.h-1)/4;by++)for(int bx=r.x/4;bx<=(r.x+r.w-1)/4;bx++){
            long relative=blockOffset(bx,by,bw,bytes,blockHeight);
            if(!fits(relative,bytes,size)||!fits(start+relative,bytes,raw.length))return null;
            int block=start+(int)relative,c=block+(kind==1?0:8);
            int c0=b.getShort(c)&65535,c1=b.getShort(c+2)&65535,selectors=b.getInt(c+4);
            colors[0]=rgb565(c0);colors[1]=rgb565(c1);
            boolean four=kind!=1||c0>c1;
            colors[2]=mix(colors[0],colors[1],four?2:1,four?1:1);
            colors[3]=four?mix(colors[0],colors[1],1,2):0;
            long abits=0;
            if(kind==2)abits=b.getLong(block);
            if(kind==3){
                alpha[0]=raw[block]&255;alpha[1]=raw[block+1]&255;
                if(alpha[0]>alpha[1])for(int i=1;i<=6;i++)alpha[i+1]=((7-i)*alpha[0]+i*alpha[1])/7;
                else{for(int i=1;i<=4;i++)alpha[i+1]=((5-i)*alpha[0]+i*alpha[1])/5;alpha[6]=0;alpha[7]=255;}
                for(int i=0;i<6;i++)abits|=(long)(raw[block+2+i]&255)<<(8*i);
            }
            for(int j=0;j<16;j++){
                int x=bx*4+j%4-r.x,y=by*4+j/4-r.y;if(x<0||y<0||x>=r.w||y>=r.h)continue;
                int color=colors[(selectors>>>(2*j))&3];
                int a=kind==2?(int)((abits>>>(4*j))&15)*17:kind==3?alpha[(int)((abits>>>(3*j))&7)]:Color.alpha(color);
                pixels[y*r.w+x]=(color&0xffffff)|(a<<24);
            }
        }
        boolean visible=false;for(int pixel:pixels)if((pixel>>>24)!=0){visible=true;break;}
        return visible?finish(pixels,r):null;
    }
    private static int channel(int v,int mask){int shift=Integer.numberOfTrailingZeros(mask);long max=Integer.toUnsignedLong(mask>>>shift);return max==0?0:(int)(Integer.toUnsignedLong((v&mask)>>>shift)*255/max);}
    private static Bitmap finish(int[] pixels,Region r){
        // Preserve the original atlas region, including simple horizontal/vertical flips.
        if(r.orientation!=0){int[] copy=pixels.clone();for(int y=0;y<r.h;y++)for(int x=0;x<r.w;x++)pixels[y*r.w+x]=copy[((r.orientation&2)!=0?r.h-1-y:y)*r.w+((r.orientation&1)!=0?r.w-1-x:x)];}
        Bitmap icon=Bitmap.createBitmap(pixels,r.w,r.h,Bitmap.Config.ARGB_8888);
        float scale=Math.min(1f,64f/Math.max(r.w,r.h));int sw=Math.max(1,Math.round(r.w*scale)),sh=Math.max(1,Math.round(r.h*scale));
        Bitmap small=Bitmap.createScaledBitmap(icon,sw,sh,true);
        Bitmap square=Bitmap.createBitmap(64,64,Bitmap.Config.ARGB_8888);
        new android.graphics.Canvas(square).drawBitmap(small,(64-sw)/2f,(64-sh)/2f,null);
        return square;
    }
    private static int rgb565(int v){return Color.rgb(((v>>11)&31)*255/31,((v>>5)&63)*255/63,(v&31)*255/31);}
    private static int mix(int a,int b,int x,int y){return Color.rgb((Color.red(a)*x+Color.red(b)*y)/(x+y),(Color.green(a)*x+Color.green(b)*y)/(x+y),(Color.blue(a)*x+Color.blue(b)*y)/(x+y));}
}

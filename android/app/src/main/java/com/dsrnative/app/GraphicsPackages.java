package com.dsrnative.app;

import android.app.Activity;
import android.app.ActivityManager;
import android.content.Context;
import android.net.Uri;
import android.os.Build;
import android.provider.OpenableColumns;
import android.database.Cursor;
import org.json.JSONObject;
import java.io.*;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.util.*;
import java.util.zip.*;

/** Versioned graphics-only exchange. Never imports paths, saves, developer flags or arbitrary settings. */
final class GraphicsPackages {
    private static final long MAX_ARCHIVE = 160L * 1024 * 1024;
    private static final long MAX_EXPANDED = 512L * 1024 * 1024;
    private static final int MAX_TEXT = 256 * 1024;
    private static final String FORMAT = "dsrm.graphics";
    private static final Map<String,String> DEFAULTS = new LinkedHashMap<>();
    private static final Map<String,String> RULES = new LinkedHashMap<>();
    static {
        rule("gpu_driver","system","driver");
        rule("fps","60","30|45|60|auto|unlocked");
        rule("min_fps",null,"i:15:30");
        rule("render_scale","1.00","n:0.25:1");
        rule("adaptive_output_scale","0.85","n:0.70:1");
        rule("exposure","1.37","n:0.25:4");
        rule("gamma",null,"n:0.5:3");
        rule("fsr_sharpness","0.70","n:0:1");
        rule("mailbox_margin",null,"n:0:30");
        rule("present_mode","fifo","fifo|mailbox");
        rule("aspect_ratio","16:9","16:9|auto|4:3|21:9");
        rule("anisotropy","-1","i:-1:16");
        rule("geo_cache_mb","192","i:32:512");
        rule("tex_cache_mb","512","i:0:4096");
        rule("astc_block","4","4|6|8");
        // Enhanced AA uses 0 = off, 1-3 = edge search, 4-6 = directional,
        // and 7-9 = hybrid. Keep the full enum when importing/exporting presets.
        rule("fxaa","0","i:0:9");
        for (String k : "mali_bc skip_prepass skip_hidden fps_counter enhanced_dof_focus".split(" "))
            rule(k, k.equals("enhanced_dof_focus") ? "1" : "0","0|1|2");
        rule("enhanced_phantom_quality","2","0|1|2|3|4");
        for (String k : "shadow_quality color_grade enhanced_water_quality enhanced_motion_blur".split(" "))
            rule(k, k.equals("shadow_quality") ? "3" : k.equals("color_grade") ? "0" : "1","0|1|2|3");
        for (String k : "enhanced_post_fx enhanced_grade enhanced_glow enhanced_detail enhanced_bloom enhanced_ao enhanced_dof fsr_half".split(" "))
            rule(k,"1","0|1");
        for (String k : "enhanced_vignette enhanced_exposure enhanced_water native_frame_repeat low_latency adaptive_output thermal_control xclipse_enhanced performance_mode fsr rcas_only sharp_hud texture_mip_skip bc3_etc2 bc_astc mali_barriers mali_tile_turbo late_depth".split(" "))
            rule(k,"0","0|1");
        for (String k : "async_pipelines pin_render_thread record_thread fast_cores gpu_compression lrz_workaround shader_depth_test compositor_scaling render_pass_objects bc_etc2 bc_enabler mailbox_pacing split_submit disable_bloom pass_load_skip recorder_copies lighter_post_fx".split(" "))
            rule(k,null,"0|1");
    }
    private static void rule(String k,String def,String r) { RULES.put(k,r); if(def!=null) DEFAULTS.put(k,def); }
    private static boolean filename(String v) {
        return v != null && v.length() <= 160 && v.matches("[A-Za-z0-9][A-Za-z0-9_. +()-]*") && !v.contains("..");
    }
    private static boolean driverFile(String v) { return filename(v) && (v.endsWith(".zip") || v.endsWith(".so")); }
    private static boolean valid(String k,String v) {
        String r=RULES.get(k);
        if(r==null || v==null || v.length()>160 || v.indexOf('\n')>=0 || v.indexOf('\r')>=0) return false;
        if(r.equals("driver")) return filename(v) && (driverFile(v) || Arrays.asList("system","Turnip_Gen8_V39","malisx2","PanVK-FristOneRR-V.3.7.0","RADV_Xclipse_cc87fdf").contains(v));
        if(r.startsWith("n:") || r.startsWith("i:")) {
            try {
                if(!v.matches(r.startsWith("i:") ? "-?[0-9]+" : "-?[0-9]+(\\.[0-9]+)?")) return false;
                String[] p=r.split(":"); double n=Double.parseDouble(v);
                return Double.isFinite(n) && n>=Double.parseDouble(p[1]) && n<=Double.parseDouble(p[2]);
            } catch(Exception e) { return false; }
        }
        return Arrays.asList(r.split("\\|")).contains(v);
    }
    private static Map<String,String> snapshot(Map<String,String> current) {
        Map<String,String> out=new LinkedHashMap<>(DEFAULTS);
        for(String k:RULES.keySet()) if(valid(k,current.get(k))) out.put(k,current.get(k));
        return out;
    }
    private static JSONObject device(Activity a,String running) throws Exception {
        JSONObject d=new JSONObject();
        d.put("manufacturer",Build.MANUFACTURER); d.put("model",Build.MODEL);
        d.put("android",Build.VERSION.RELEASE); d.put("api",Build.VERSION.SDK_INT);
        if(Build.VERSION.SDK_INT>=31) { d.put("soc",Build.SOC_MODEL); d.put("socManufacturer",Build.SOC_MANUFACTURER); }
        ActivityManager am=(ActivityManager)a.getSystemService(Context.ACTIVITY_SERVICE);
        if(am!=null){ ActivityManager.MemoryInfo m=new ActivityManager.MemoryInfo(); am.getMemoryInfo(m); d.put("ramMiB",m.totalMem/1048576); }
        d.put("abi",Build.SUPPORTED_ABIS.length==0?"":Build.SUPPORTED_ABIS[0]);
        d.put("runningDriver",running);
        try { d.put("appVersion",a.getPackageManager().getPackageInfo(a.getPackageName(),0).versionName); } catch(Exception ignored){}
        return d;
    }
    private static byte[] json(Activity a,Map<String,String> values,String running) throws Exception {
        JSONObject obj=new JSONObject(); obj.put("format",FORMAT); obj.put("version",1);
        obj.put("device",device(a,running)); obj.put("graphics",new JSONObject(values));
        return obj.toString(2).getBytes(StandardCharsets.UTF_8);
    }
    private static byte[] txt(Activity a,Map<String,String> values,String running) throws Exception {
        StringBuilder b=new StringBuilder("# DSRM graphics preset v1\n# device: "+device(a,running).toString()+"\n");
        for(Map.Entry<String,String> e:values.entrySet()) b.append(e.getKey()).append(" = ").append(e.getValue()).append('\n');
        return b.toString().getBytes(StandardCharsets.UTF_8);
    }
    static void exportPreset(Activity a,Uri uri,String format,Map<String,String> current,File drivers,String running) throws Exception {
        Map<String,String> values=snapshot(current);
        File external=null;
        String chosen=values.get("gpu_driver");
        if("zip-driver".equals(format) && driverFile(chosen)){
            external=new File(drivers,chosen);
            if(!external.isFile()) throw new IOException("Selected external driver is missing.");
            if(external.length()>MAX_ARCHIVE) throw new IOException("External driver exceeds package limit.");
            validateDriver(external);
        }
        try(OutputStream out=a.getContentResolver().openOutputStream(uri,"wt")){
            if(out==null) throw new IOException("Cannot open destination.");
            if(format.startsWith("zip")){
                try(ZipOutputStream zip=new ZipOutputStream(out)){
                    zip.putNextEntry(new ZipEntry("graphics.json")); zip.write(json(a,values,running)); zip.closeEntry();
                    if(external!=null){
                        zip.putNextEntry(new ZipEntry("drivers/"+chosen));
                        try(InputStream in=new FileInputStream(external)){copy(in,zip,MAX_ARCHIVE);}
                        zip.closeEntry();
                    }
                }
            } else out.write(format.equals("txt")?txt(a,values,running):json(a,values,running));
        }
    }
    static final class Import implements AutoCloseable {
        final Map<String,String> values=new LinkedHashMap<>();
        File driver; String driverName; String device=""; int ignored;
        public void close(){ if(driver!=null)driver.delete(); }
    }
    private static String name(Activity a,Uri uri){
        try(Cursor c=a.getContentResolver().query(uri,new String[]{OpenableColumns.DISPLAY_NAME},null,null,null)){
            if(c!=null&&c.moveToFirst())return c.getString(0);
        }catch(Exception ignored){}
        return "external-driver.zip";
    }
    private static long copy(InputStream in,OutputStream out,long max)throws IOException{
        byte[] buf=new byte[65536]; long total=0; int n;
        while((n=in.read(buf))!=-1){ if(n==0)continue; total+=n; if(total>max)throw new IOException("Package size limit exceeded."); if(out!=null)out.write(buf,0,n); }
        return total;
    }
    private static byte[] read(InputStream in,long max)throws IOException{
        ByteArrayOutputStream b=new ByteArrayOutputStream();copy(in,b,max);return b.toByteArray();
    }
    private static boolean safeEntry(String path){
        if(path==null||path.isEmpty()||path.length()>220||path.startsWith("/")||path.indexOf('\\')>=0||path.indexOf(':')>=0)return false;
        for(String p:path.split("/"))if(p.isEmpty()||p.equals(".")||p.equals(".."))return false;
        return true;
    }
    private static void add(Import p,String k,String v)throws IOException{
        if(!RULES.containsKey(k)){p.ignored++;return;}
        if(!valid(k,v))throw new IOException("Invalid graphics value: "+k);
        p.values.put(k,v);
    }
    private static void parse(Import p,byte[] data)throws Exception{
        String s=new String(data,StandardCharsets.UTF_8).replaceFirst("^\\uFEFF","").trim();
        if(s.startsWith("{")){
            JSONObject root=new JSONObject(s);
            JSONObject values=root;
            if(root.has("graphics")){
                if(!FORMAT.equals(root.optString("format"))||root.optInt("version",-1)!=1)throw new IOException("Unsupported preset format/version.");
                values=root.getJSONObject("graphics");
                JSONObject d=root.optJSONObject("device");
                if(d!=null)p.device=(d.optString("manufacturer")+" "+d.optString("model")+" / "+d.optString("soc")).trim();
            }
            for(Iterator<String> i=values.keys();i.hasNext();){
                String k=i.next();Object v=values.get(k);
                if(v instanceof Boolean)v=((Boolean)v)?"1":"0";
                add(p,k,String.valueOf(v));
            }
        }else{
            for(String line:s.split("\\r?\\n")){
                line=line.trim(); if(line.isEmpty()||line.startsWith("#"))continue;
                int eq=line.indexOf('=');if(eq<=0)throw new IOException("Invalid TXT preset line.");
                add(p,line.substring(0,eq).trim(),line.substring(eq+1).trim());
            }
        }
    }
    static Import readImport(Activity a,Uri uri)throws Exception{
        Import p=new Import(); File input=File.createTempFile("graphics-in-",".tmp",a.getCacheDir());
        try{
            try(InputStream in=a.getContentResolver().openInputStream(uri);OutputStream out=new FileOutputStream(input)){
                if(in==null)throw new IOException("Cannot open preset.");copy(in,out,MAX_ARCHIVE);
            }
            boolean zip;
            try(InputStream in=new FileInputStream(input)){zip=in.read()==0x50&&in.read()==0x4b;}
            if(!zip){try(InputStream in=new FileInputStream(input)){parse(p,read(in,MAX_TEXT));}}
            else{
                boolean preset=false;
                try(ZipFile z=new ZipFile(input)){
                    Set<String> seen=new HashSet<>();Enumeration<? extends ZipEntry> es=z.entries();
                    while(es.hasMoreElements()){
                        ZipEntry e=es.nextElement(); String n=e.getName();
                        if(seen.size()>=256||!safeEntry(n)||!seen.add(n))throw new IOException("Unsafe or duplicate ZIP entry.");
                        if(e.isDirectory())continue;
                        if(n.equals("graphics.json")||n.equals("settings.txt")||n.equals("graphics.txt")){
                            if(preset)throw new IOException("Multiple graphics presets in ZIP.");
                            try(InputStream in=z.getInputStream(e)){parse(p,read(in,MAX_TEXT));}preset=true;
                        }else if(n.startsWith("drivers/")&&driverFile(n.substring(8))){
                            if(p.driver!=null)throw new IOException("Only one external driver per package is supported.");
                            p.driverName=n.substring(8);
                            p.driver=File.createTempFile("graphics-driver-",p.driverName.endsWith(".zip")?".zip":".so",a.getCacheDir());
                            try(InputStream in=z.getInputStream(e);OutputStream out=new FileOutputStream(p.driver)){copy(in,out,MAX_ARCHIVE);}
                        }
                    }
                }
                if(!preset&&p.driver==null){
                    String n=name(a,uri);if(!driverFile(n)||!n.endsWith(".zip"))n="external-driver.zip";
                    p.driverName=n;p.driver=File.createTempFile("graphics-driver-",".zip",a.getCacheDir());
                    Files.copy(input.toPath(),p.driver.toPath(),StandardCopyOption.REPLACE_EXISTING);
                }
                if(p.driver!=null){
                    validateDriver(p.driver);
                    if(p.values.containsKey("gpu_driver")&&!p.driverName.equals(p.values.get("gpu_driver")))
                        throw new IOException("Bundled external driver does not match preset selection.");
                    p.values.put("gpu_driver",p.driverName);
                }
            }
            if(p.values.isEmpty())throw new IOException("No supported graphics settings found.");
            return p;
        }catch(Exception e){p.close();throw e;}finally{input.delete();}
    }
    private static void elf(InputStream in)throws IOException{
        byte[] h=new byte[20];new DataInputStream(in).readFully(h);
        if(h[0]!=0x7f||h[1]!='E'||h[2]!='L'||h[3]!='F'||h[4]!=2||h[5]!=1||h[16]!=3||h[17]!=0||(h[18]&255)!=183||h[19]!=0)
            throw new IOException("Expected an ARM64 ELF shared library.");
    }
    private static void validateDriver(File f)throws Exception{
        if(f.getName().endsWith(".so")){try(InputStream in=new FileInputStream(f)){elf(in);}return;}
        Set<String> seen=new HashSet<>(), libs=new HashSet<>();String main=null;long total=0;
        try(ZipFile z=new ZipFile(f)){
            Enumeration<? extends ZipEntry> es=z.entries();
            while(es.hasMoreElements()){
                ZipEntry e=es.nextElement();String n=e.getName();
                if(seen.size()>=256||!safeEntry(n)||!seen.add(n))throw new IOException("Unsafe driver ZIP entry.");
                if(e.isDirectory())continue;
                if(n.endsWith(".so")){
                    if(!driverFile(n))throw new IOException("Driver libraries must be at ZIP root.");
                    try(InputStream in=z.getInputStream(e)){elf(in);total+=20+copy(in,null,MAX_EXPANDED-total-20);}libs.add(n);
                }else if(n.equals("meta.json")){
                    try(InputStream in=z.getInputStream(e)){byte[] b=read(in,4095);total+=b.length;main=new JSONObject(new String(b,StandardCharsets.UTF_8)).optString("libraryName",null);}
                }else{
                    if(n.endsWith("meta.json"))throw new IOException("Driver metadata must be at ZIP root.");
                    try(InputStream in=z.getInputStream(e)){total+=copy(in,null,MAX_EXPANDED-total);}
                }
                if(total>MAX_EXPANDED)throw new IOException("Expanded driver exceeds limit.");
            }
        }
        if(libs.isEmpty()||(main!=null&&!libs.contains(main)))throw new IOException("Driver ZIP has no valid Vulkan library.");
    }
    static String installDriver(Import p,File dir)throws Exception{
        if(p.driver==null||!driverFile(p.driverName))throw new IOException("Invalid driver.");
        if(!dir.isDirectory()&&!dir.mkdirs())throw new IOException("Cannot create driver directory.");
        File dest=new File(dir,p.driverName);
        if(dest.exists()){
            String ext=p.driverName.endsWith(".zip")?".zip":".so";
            dest=File.createTempFile("imported-driver-",ext,dir);
        }
        File temp=File.createTempFile("graphics-stage-",".tmp",dir);
        try{
            Files.copy(p.driver.toPath(),temp.toPath(),StandardCopyOption.REPLACE_EXISTING);
            Files.move(temp.toPath(),dest.toPath(),StandardCopyOption.ATOMIC_MOVE,StandardCopyOption.REPLACE_EXISTING);
        }finally{temp.delete();}
        return dest.getName();
    }
    static File backupFile(Activity a){return new File(a.getFilesDir(),"graphics-import-backup.json");}
    static void saveBackup(Activity a,Map<String,String> old,Map<String,String> changes)throws Exception{
        JSONObject j=new JSONObject();
        for(String k:changes.keySet())j.put(k,valid(k,old.get(k))?old.get(k):JSONObject.NULL);
        File f=backupFile(a),t=File.createTempFile("graphics-backup-",".tmp",a.getFilesDir());
        try{
            try(OutputStream o=new FileOutputStream(t)){o.write(j.toString().getBytes(StandardCharsets.UTF_8));}
            Files.move(t.toPath(),f.toPath(),StandardCopyOption.ATOMIC_MOVE,StandardCopyOption.REPLACE_EXISTING);
        }finally{t.delete();}
    }
    static Map<String,String> readBackup(Activity a)throws Exception{
        Map<String,String> m=new LinkedHashMap<>();
        try(InputStream in=new FileInputStream(backupFile(a))){
            JSONObject j=new JSONObject(new String(read(in,MAX_TEXT),StandardCharsets.UTF_8));
            for(Iterator<String> i=j.keys();i.hasNext();){
                String k=i.next();if(RULES.containsKey(k)){
                    if(j.isNull(k))m.put(k,null);else if(valid(k,j.getString(k)))m.put(k,j.getString(k));
                }
            }
        }
        return m;
    }
    private GraphicsPackages(){}
}

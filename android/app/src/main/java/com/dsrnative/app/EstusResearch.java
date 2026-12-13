package com.dsrnative.app;

import java.io.*;
import java.nio.*;
import java.util.*;

/** Developer-only local observations. No asset or guest-memory writes. */
final class EstusResearch {
    private EstusResearch() {}
    static String actionLine(String sample) {
        String prefix="Enhanced Estus (somente leitura): ";
        int at=sample.indexOf(prefix);
        if(at<0)return "Contexto nativo indisponível";
        int end=sample.indexOf('\n',at);
        return sample.substring(at+prefix.length(),end<0?sample.length():end).trim();
    }
    static final class Capture {
        private static final int LIMIT=120;
        private final ArrayDeque<String> rows=new ArrayDeque<>();
        private String mode="";
        private long start=-1;
        private boolean active;
        void start(String mode){clear();this.mode=mode;active=true;}
        void stop(){active=false;}
        void clear(){stop();rows.clear();mode="";start=-1;}
        boolean active(){return active;}
        void add(long now,String sample){
            if(!active)return;
            if(start<0)start=now;
            if(rows.size()==LIMIT){stop();return;}
            rows.addLast((now-start)+" ms | "+actionLine(sample));
            if(rows.size()==LIMIT)stop();
        }
        String summary(){return "Captura "+(mode.isEmpty()?"—":mode)+" · "+(active?"ATIVA":"PARADA")+" · "+rows.size()+"/"+LIMIT+" amostras";}
        String report(){return summary()+"\n"+String.join("\n",rows);}
    }
    private static final int MAX_HEADER=32*1024*1024, MAX_BUCKETS=100000, MAX_ENTRIES=200000;
    private static final String[] ROOTS={"chr/","chr/esd/","chr/patch/","chr/anim/","chr/dlc/","chr_dlc/","script/","script/chr/","chresdpatch/","chranibnd/","chranibnd_dlc/"};
    private static List<String> candidates(){
        List<String> stems=new ArrayList<>(Arrays.asList("c0000.esd","c0000.anibnd","c0000_a00_lo.anibnd","c0000_a00_md.anibnd","c0000_a00_hi.anibnd","c0000_dlc.anibnd"));
        for(int i=0;i<10;i++)stems.add("c0000_a"+i+"x.anibnd");
        List<String> paths=new ArrayList<>();
        for(String root:ROOTS)for(String stem:stems){paths.add(root+stem);paths.add(root+stem+".dcx");}
        return paths;
    }
    static int hash(String p){int h=0;for(char c:("/"+p.toLowerCase(Locale.ROOT)).toCharArray())h=h*37+c;return h;}
    private static boolean fits(long pos,long size,long end){return pos>=0&&size>=0&&pos<=end&&size<=end-pos;}
    static String assets(File dir){
        List<String> paths=candidates();
        Map<Integer,List<String>> hashes=new HashMap<>();
        List<String> found=new ArrayList<>(), statuses=new ArrayList<>();
        for(String path:paths){
            if(Thread.currentThread().isInterrupted())return "Verificação interrompida.";
            hashes.computeIfAbsent(hash(path),k->new ArrayList<>()).add(path);
            File loose=new File(dir,path);
            if(loose.isFile()&&loose.length()>0)found.add("Arquivo local: "+path+" ("+loose.length()+" B)");
        }
        for(int i=0;i<4;i++){
            if(Thread.currentThread().isInterrupted())return "Verificação interrompida.";
            File hdr=new File(dir,"dvdbnd"+i+".bhd5"), data=new File(dir,"dvdbnd"+i+".bdt");
            if(!hdr.isFile()||!data.isFile()){statuses.add("dvdbnd"+i+": ausente");continue;}
            try{statuses.add("dvdbnd"+i+": "+scan(hdr,data.length(),hashes,found,i));}
            catch(IOException|RuntimeException ex){statuses.add("dvdbnd"+i+": formato não confirmado");}
        }
        Collections.sort(found);
        return "RomFS · candidatos (não validados)\n"+String.join("\n",statuses)+"\n"+(found.isEmpty()?"Nenhum caminho candidato encontrado; aliases físicos podem ser diferentes.":String.join("\n",found))+"\nCorrespondência de hash não comprova identidade, compatibilidade ou transições.";
    }
    private static String scan(File hdr,long dataSize,Map<Integer,List<String>> hashes,List<String> found,int archive)throws IOException{
        long length=hdr.length();
        if(length<32||length>MAX_HEADER)return "tamanho não suportado";
        byte[] raw=new byte[(int)length];
        try(DataInputStream in=new DataInputStream(new BufferedInputStream(new FileInputStream(hdr)))){in.readFully(raw);}
        ByteBuffer b=ByteBuffer.wrap(raw).order(ByteOrder.LITTLE_ENDIAN);
        if(b.getInt(0)!=0x35444842||(raw[4]&255)!=255||b.getInt(8)!=1)return "BHD5 não suportado";
        int buckets=b.getInt(16);long table=b.getLong(24);
        if(buckets<0||buckets>MAX_BUCKETS||!fits(table,buckets*16L,length))return "tabela inválida";
        List<String> matches=new ArrayList<>();
        int entries=0;
        for(int i=0;i<buckets;i++){
            if(Thread.currentThread().isInterrupted())return "interrompido";
            int p=(int)table+i*16,n=b.getInt(p);long start=b.getLong(p+8);
            if(n<0||n>MAX_ENTRIES-entries||!fits(start,n*16L,length))return "índice inválido";
            entries+=n;
            for(int j=0;j<n;j++){
                int q=(int)start+j*16,key=b.getInt(q),size=b.getInt(q+4);long offset=b.getLong(q+8);
                List<String> names=hashes.get(key);
                if(names==null||size<=0||!fits(offset,size,dataSize))continue;
                if(matches.size()>=512)return "muitos candidatos; recusado";
                matches.add("Hash em dvdbnd"+archive+": "+String.join(" / ",names)+" ("+size+" B)");
            }
        }
        found.addAll(matches);
        return entries+" entradas examinadas";
    }
}

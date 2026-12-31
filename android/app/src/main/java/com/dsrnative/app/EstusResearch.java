package com.dsrnative.app;

import java.io.*;
import java.nio.*;
import java.util.*;

/** Developer-only local observations. No asset or guest-memory writes. */
final class EstusResearch {
    private EstusResearch() {}
    private static String line(String sample,String prefix){
        int at=sample.indexOf(prefix);
        if(at<0)return "";
        int end=sample.indexOf('\n',at);
        return sample.substring(at+prefix.length(),end<0?sample.length():end).trim();
    }
    static String actionLine(String sample) {
        String frame=line(sample,"Enhanced Estus frame: ");
        String worker=line(sample,"Enhanced Estus (somente leitura): ");
        if(frame.startsWith("ladderRaw="))return frame+" · fonte=frame";
        if(worker.startsWith("ladderRaw="))return worker+" · fonte=worker";
        String result="Contexto nativo indisponível";
        for(String detail:new String[]{frame,worker,line(sample,"Cadeia: "),line(sample,"Perfil: "),line(sample,"Build ID: "),line(sample,"World Research · "),line(sample,"Erro JNI: ")})
            if(!detail.isEmpty())result+=" · "+detail;
        return result;
    }
    static final class Capture {
        private static final int LIMIT=120;
        private final ArrayDeque<String> rows=new ArrayDeque<>();
        private String mode="";
        private long start=-1;
        private boolean active;
        private int valid;
        void start(String mode){clear();this.mode=mode;active=true;}
        void stop(){active=false;}
        void clear(){stop();rows.clear();mode="";start=-1;valid=0;}
        boolean active(){return active;}
        void add(long now,String sample){
            if(!active)return;
            if(start<0)start=now;
            if(rows.size()==LIMIT){stop();return;}
            String line=actionLine(sample);
            if(line.startsWith("ladderRaw="))valid++;
            rows.addLast((now-start)+" ms | "+line);
            if(rows.size()==LIMIT)stop();
        }
        String summary(){return "Captura "+(mode.isEmpty()?"—":mode)+" · "+(active?"ATIVA":"PARADA")+" · "+rows.size()+"/"+LIMIT+" amostras · válidas: "+valid;}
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
    private static final int MAX_ESD=16*1024*1024;
    private static final class EsdSlice {
        final File file; final long offset; final int size;
        EsdSlice(File file,long offset,int size){this.file=file;this.offset=offset;this.size=size;}
    }
    // Export only the user's local player ESD, never any save, arbitrary path or archive.
    // Hash matches are candidates; reject ambiguous distinct decoded contents.
    static String exportPlayerEsd(File dir,File destination)throws IOException{
        Map<Integer,List<String>> hashes=new HashMap<>();
        List<EsdSlice> slices=new ArrayList<>();
        for(String path:candidates()){
            if(!path.endsWith("/c0000.esd")&&!path.endsWith("/c0000.esd.dcx"))continue;
            hashes.computeIfAbsent(hash(path),k->new ArrayList<>()).add(path);
            File f=new File(dir,path);
            if(f.isFile()&&f.length()>0&&f.length()<=MAX_ESD)slices.add(new EsdSlice(f,0,(int)f.length()));
        }
        for(int i=0;i<4;i++){
            if(Thread.currentThread().isInterrupted())throw new InterruptedIOException();
            File hdr=new File(dir,"dvdbnd"+i+".bhd5"),data=new File(dir,"dvdbnd"+i+".bdt");
            if(!hdr.isFile()||!data.isFile())continue;
            scan(hdr,data.length(),hashes,new ArrayList<>(),i,data,slices);
        }
        byte[] selected=null;
        for(EsdSlice s:slices){
            if(Thread.currentThread().isInterrupted())throw new InterruptedIOException();
            byte[] raw=new byte[s.size];
            try(RandomAccessFile in=new RandomAccessFile(s.file,"r")){
                if(!fits(s.offset,s.size,in.length()))continue;
                in.seek(s.offset);in.readFully(raw);
            }
            byte[] decoded=decodeEsd(raw);
            if(decoded==null)continue;
            if(selected!=null&&!Arrays.equals(selected,decoded))
                throw new IOException("Mais de um ESD candidato diferente; não foi escolhido automaticamente.");
            selected=decoded;
        }
        if(selected==null)return "ESD não encontrado em formato suportado. Nenhum arquivo exportado.";
        if(Thread.currentThread().isInterrupted())throw new InterruptedIOException();
        if(!destination.isDirectory()&&!destination.mkdirs())throw new IOException("Diretório indisponível");
        File out=File.createTempFile("c0000-candidato-",".esd",destination);
        boolean complete=false;
        try(FileOutputStream stream=new FileOutputStream(out)){
            stream.write(selected);stream.getFD().sync();
            if(Thread.currentThread().isInterrupted())throw new InterruptedIOException();
            complete=true;
        }finally{if(!complete)out.delete();}
        return "ESD candidato exportado localmente: "+out.getAbsolutePath()+" ("+selected.length+" B). Identidade ainda precisa ser validada.";
    }
    static byte[] decodeEsd(byte[] raw){
        if(raw.length<32||raw.length>MAX_ESD)return null;
        byte[] data=raw;
        if(raw[0]=='D'&&raw[1]=='C'&&raw[2]=='X'&&raw[3]==0){
            if(raw.length<76||raw[24]!='D'||raw[25]!='C'||raw[26]!='S'||raw[27]!=0||
               raw[40]!='D'||raw[41]!='F'||raw[42]!='L'||raw[43]!='T')return null;
            ByteBuffer b=ByteBuffer.wrap(raw).order(ByteOrder.BIG_ENDIAN);
            int expected=b.getInt(28),packed=b.getInt(32);
            if(expected<32||expected>MAX_ESD||packed<=0||!fits(76,packed,raw.length))return null;
            java.util.zip.Inflater inf=new java.util.zip.Inflater();
            try{
                inf.setInput(raw,76,packed);data=new byte[expected];int pos=0;
                while(pos<expected&&!inf.finished()){
                    if(Thread.currentThread().isInterrupted())return null;
                    int n=inf.inflate(data,pos,expected-pos);if(n<=0)return null;pos+=n;
                }
                if(pos!=expected||!inf.finished())return null;
            }catch(java.util.zip.DataFormatException ex){return null;}finally{inf.end();}
        }
        // ESD magic only; this is not an action-graph validator.
        if((data[0]!='f'&&data[0]!='F')||data[1]!='S'||data[2]!='S'||data[3]!='L')return null;
        return data;
    }
    private static String scan(File hdr,long dataSize,Map<Integer,List<String>> hashes,List<String> found,int archive)throws IOException{
        return scan(hdr,dataSize,hashes,found,archive,null,null);
    }
    private static String scan(File hdr,long dataSize,Map<Integer,List<String>> hashes,List<String> found,int archive,File data,List<EsdSlice> slices)throws IOException{
        long length=hdr.length();
        if(length<32||length>MAX_HEADER)return "tamanho não suportado";
        byte[] raw=new byte[(int)length];
        try(DataInputStream in=new DataInputStream(new BufferedInputStream(new FileInputStream(hdr)))){in.readFully(raw);}
        ByteBuffer b=ByteBuffer.wrap(raw).order(ByteOrder.LITTLE_ENDIAN);
        if(b.getInt(0)!=0x35444842||(raw[4]&255)!=255||b.getInt(8)!=1)return "BHD5 não suportado";
        int buckets=b.getInt(16);long table=b.getLong(24);
        if(buckets<0||buckets>MAX_BUCKETS||!fits(table,buckets*16L,length))return "tabela inválida";
        List<String> matches=new ArrayList<>();
        List<EsdSlice> candidateSlices=new ArrayList<>();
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
                if(slices!=null&&size<=MAX_ESD)candidateSlices.add(new EsdSlice(data,offset,size));
            }
        }
        found.addAll(matches);
        if(slices!=null)slices.addAll(candidateSlices);
        return entries+" entradas examinadas";
    }
}

package com.dsrnative.app;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.util.*;

/**
 * Read-only DS1-format EMEVD discovery. Opcode schema, not a list of achievements.
 * Direct literal awards and one-level same-file event initialization arguments are supported.
 * Unknown formats, unresolved parameters and absent text are reported, never guessed.
 */
final class AchievementCatalog {
    static final int MAX_IDS=1024, MAX_TEXT=4096;
    static final class Entry {
        final int id;
        String name="",description="",textSource="";
        final Set<String> origins=new LinkedHashSet<>();
        Entry(int id){this.id=id;}
    }
    final TreeMap<Integer,Entry> entries=new TreeMap<>();
    int eventFiles, rejectedFiles, unresolvedParameters, textTables, esdFiles, rejectedEsd, unresolvedEsd, messageBundles, messageMembers;
    int archiveEntries, archiveProbed, archiveCandidates, archiveRejected;
    boolean archiveLimited;
    int paramTables,paramRows,paramRefs,paramRejected;
    int eventRefs,esdRefs;
    private final Set<String> paramSources=new HashSet<>();
    private Entry entry(int id){
        if(id<0||id>0x7ffffffe)return null;
        Entry e=entries.get(id);
        if(e==null&&entries.size()<MAX_IDS){e=new Entry(id);entries.put(id,e);}
        return e;
    }
    private void award(int id,String source,int event){
        Entry e=entry(id);
        if(e!=null){eventRefs++;if(e.origins.size()<12)e.origins.add(source+" · event "+Integer.toUnsignedString(event));}
    }
    private static boolean range(long off,long len,long limit){return off>=0&&len>=0&&off<=limit&&len<=limit-off;}
    private static final class Deferred {
        final int event,source;
        Deferred(int event,int source){this.event=event;this.source=source;}
    }
    private static final class Call {
        final int event,pos,size;
        Call(int event,int pos,int size){this.event=event;this.pos=pos;this.size=size;}
    }
    void events(byte[] data,String source){
        if(data==null)return;
        if(data.length<84||data.length>48*1024*1024||data[0]!='E'||data[1]!='V'||data[2]!='D'||data[3]!=0||
            (data[4]!=0&&data[4]!=1)||data[5]!=0||data[6]!=0||data[7]!=0){rejectedFiles++;return;}
        ByteBuffer b=ByteBuffer.wrap(data).order(data[4]==1?ByteOrder.BIG_ENDIAN:ByteOrder.LITTLE_ENDIAN);
        int size=b.getInt(12),ec=b.getInt(16),eo=b.getInt(20),ic=b.getInt(24),io=b.getInt(28),
            pc=b.getInt(48),po=b.getInt(52),al=b.getInt(64),ao=b.getInt(68);
        if(b.getInt(8)!=0xcc||size<84||size>data.length||ec<0||ec>100000||ic<0||ic>500000||pc<0||pc>500000||
            eo<84||io<84||po<84||ao<84||!range(eo,28L*ec,size)||!range(io,24L*ic,size)||
            !range(po,20L*pc,size)||!range(ao,al,size)){rejectedFiles++;return;}
        // Validate all event ranges before publishing any rows from this file.
        long totalI=0,totalP=0;
        for(int i=0;i<ec;i++){
            int p=eo+28*i,n=b.getInt(p+4),off=b.getInt(p+8),pn=b.getInt(p+12),pOff=b.getInt(p+16);
            if(n<0||pn<0||(totalI+=n)>ic||(totalP+=pn)>pc||
                (n>0&&(!range(off,24L*n,24L*ic)||off%24!=0))||
                (pn>0&&(!range(pOff,20L*pn,20L*pc)||pOff%20!=0))){rejectedFiles++;return;}
            for(int k=0;k<pn;k++){
                int q=po+pOff+20*k,idx=b.getInt(q),target=b.getInt(q+4),src=b.getInt(q+8),bytes=b.getInt(q+12);
                if(idx<0||idx>=n||target<0||src<0||bytes<=0||bytes>al){rejectedFiles++;return;}
            }
        }
        if(totalI!=ic||totalP!=pc){rejectedFiles++;return;}
        eventFiles++;
        ArrayList<Deferred> pending=new ArrayList<>();
        ArrayList<Call> calls=new ArrayList<>();
        for(int i=0;i<ec;i++){
            int p=eo+28*i,event=b.getInt(p),n=b.getInt(p+4),off=b.getInt(p+8),pn=b.getInt(p+12),pOff=b.getInt(p+16);
            Map<Integer,List<Integer>> params=new HashMap<>();
            for(int k=0;k<pn;k++){int q=po+pOff+20*k;params.computeIfAbsent(b.getInt(q),x->new ArrayList<>()).add(q);}
            for(int j=0;j<n;j++){
                int q=io+off+24*j,bank=b.getInt(q),opcode=b.getInt(q+4),len=b.getInt(q+8),arg=b.getInt(q+12);
                if(len<4||!range(arg,len,al))continue;
                int pos=ao+arg;
                List<Integer> pp=params.get(j);
                if(bank==2003&&opcode==28&&len==4){
                    if(pp==null){award(b.getInt(pos),source,event);continue;}
                    if(pp.size()==1){int v=pp.get(0);if(b.getInt(v+4)==0&&b.getInt(v+12)==4&&pending.size()<MAX_IDS){
                        pending.add(new Deferred(event,b.getInt(v+8)));continue;}}
                    unresolvedParameters++;
                }else if(bank==2000&&opcode==0&&len>=8&&pp==null&&calls.size()<100000){
                    calls.add(new Call(b.getInt(pos+4),pos+8,len-8));
                }
            }
        }
        Map<Integer,List<Call>> byEvent=new HashMap<>();
        for(Call call:calls)byEvent.computeIfAbsent(call.event,x->new ArrayList<>()).add(call);
        for(Deferred d:pending){
            boolean found=false;List<Call> matches=byEvent.get(d.event);
            if(matches!=null)for(Call call:matches)if(range(d.source,4,call.size)){
                award(b.getInt(call.pos+d.source),source,d.event);found=true;
            }
            if(!found)unresolvedParameters++;
        }
    }
    // Switch 1.0.0 native consumers verified in decompiled main:
    // weapon +0xda, accessory +0x28, goods +0x34 (direct award);
    // goods +0x32 is collection group; weapon +0xd8 is collection membership.
    // These are references to conditional native awards, not evidence of runtime unlock.
    void equipment(byte[] raw,String type,String source){
        final int direct,group;
        switch(type){
            case "EQUIP_PARAM_WEAPON_ST":direct=0xda;group=0xd8;break;
            case "EQUIP_PARAM_GOODS_ST":direct=0x34;group=0x32;break;
            case "EQUIP_PARAM_ACCESSORY_ST":direct=0x28;group=-1;break;
            default:return;
        }
        if(raw==null||raw.length<48){paramRejected++;return;}
        if(!paramSources.add(source))return;
        ByteBuffer p=ByteBuffer.wrap(raw).order(ByteOrder.LITTLE_ENDIAN);
        int n=p.getShort(10)&65535, strings=p.getInt(0);
        int end=48+12*n;
        if(n==0||n>16000||end>raw.length||strings<end||strings>raw.length){paramRejected++;return;}
        TreeSet<Integer> offsets=new TreeSet<>();
        for(int i=0;i<n;i++){int off=p.getInt(52+i*12);if(off>=end&&off<strings)offsets.add(off);}
        if(offsets.isEmpty()){paramRejected++;return;}
        paramTables++;
        Set<Integer> weaponGroups=new HashSet<>();
        for(int i=0;i<n;i++){
            int at=48+i*12,row=p.getInt(at),off=p.getInt(at+4);
            if(row<0||!offsets.contains(off))continue;
            Integer next=offsets.higher(off);int stop=next==null?strings:next;
            if(!range(off,Math.max(direct,group)+2,stop))continue;
            paramRows++;
            int id=p.getShort(off+direct);
            // Trophy manager's 41-slot domain; not an enumeration of unlocks.
            if(id>=0&&id<0x29)paramAward(id,source+" · row "+row+" · native direct");
            if(group>=0){
                int value=p.getShort(off+group);
                if(value<0)continue;
                if(type.equals("EQUIP_PARAM_GOODS_ST")){
                    if(value<0x29)paramAward(value,source+" · row "+row+" · collection group");
                }else weaponGroups.add(value);
            }
        }
        // FUN_71005fecec returns 3 only after all marked weapon groups are present.
        // This one fixed output is in the original executable, not a fabricated ID.
        if(!weaponGroups.isEmpty())paramAward(3,source+" · native collection check (+0xd8; "+weaponGroups.size()+" groups)");
    }
    private void paramAward(int id,String origin){
        Entry e=entry(id);
        if(e!=null){paramRefs++;if(e.origins.size()<12)e.origins.add(origin);}
    }
    // DS1 ESD command bank 1, index 51. Parse the declared table rather
    // than searching arbitrary byte patterns. Only literal integer arguments are accepted.
    void talk(byte[] raw,String source){
        if(raw==null||raw.length<152||raw.length>8*1024*1024){rejectedEsd++;return;}
        String magic=new String(raw,0,4,java.nio.charset.StandardCharsets.US_ASCII);
        boolean wide=magic.equals("fsSL");
        if(!wide&&!magic.equals("fSSL")){rejectedEsd++;return;}
        ByteBuffer b=ByteBuffer.wrap(raw).order(ByteOrder.LITTLE_ENDIAN);
        int start=108, inner=wide?72:44, gs=wide?32:16, ss=wide?72:36, cs=wide?56:28,
            ds=wide?24:16, as=wide?16:8;
        int length=b.getInt(20),groups=b.getInt(40),states=b.getInt(48),conditions=b.getInt(56),
            commands=b.getInt(64),args=b.getInt(72);
        if(b.getInt(4)!=1||b.getInt(8)!=1||b.getInt(12)!=1||b.getInt(16)!=84||b.getInt(24)!=6||b.getInt(32)!=1||
            b.getInt(28)!=inner||b.getInt(36)!=gs||b.getInt(44)!=ss||b.getInt(52)!=cs||
            b.getInt(60)!=ds||b.getInt(68)!=as||length<inner||!range(start,length,raw.length)||
            groups<0||states<0||conditions<0||commands<0||args<0||
            groups>10000||states>100000||conditions>200000||commands>200000||args>400000){rejectedEsd++;return;}
        long commandStart=inner+(long)groups*gs+(long)states*ss+(long)conditions*cs;
        long argStart=commandStart+(long)commands*ds, argEnd=argStart+(long)args*as;
        if(!range(commandStart,(long)commands*ds,length)||!range(argStart,(long)args*as,length)){rejectedEsd++;return;}
        // Check the command table and argument references before exposing any IDs.
        for(int i=0;i<commands;i++){
            int p=start+(int)commandStart+i*ds,bank=b.getInt(p);
            long offset=wide?b.getLong(p+8):b.getInt(p+8),count=wide?b.getLong(p+16):b.getInt(p+12);
            if((bank!=1&&bank!=5&&bank!=6&&bank!=7)||count<0||count>args||
                (count>0&&(offset<argStart||(offset-argStart)%as!=0||!range(offset,count*as,argEnd)))){
                rejectedEsd++;return;
            }
        }
        esdFiles++;
        for(int i=0;i<commands;i++){
            int p=start+(int)commandStart+i*ds;
            if(b.getInt(p)!=1||b.getInt(p+4)!=51)continue;
            long offset=wide?b.getLong(p+8):b.getInt(p+8),count=wide?b.getLong(p+16):b.getInt(p+12);
            if(count!=1){unresolvedEsd++;continue;}
            int ap=start+(int)offset;
            long exp=wide?b.getLong(ap):b.getInt(ap),n=wide?b.getLong(ap+8):b.getInt(ap+4);
            if(exp<argEnd||!range(exp,n,length)||(n!=2&&n!=6)){unresolvedEsd++;continue;}
            int pos=start+(int)exp, op=raw[pos]&255;
            if((raw[pos+(int)n-1]&255)!=0xa1){unresolvedEsd++;continue;}
            int id=n==2&&op>=0x40&&op<=0x7f?op-0x40:n==6&&op==0x82?b.getInt(pos+1):-1;
            if(id<0){unresolvedEsd++;continue;}
            Entry e=entry(id);
            if(e!=null){esdRefs++;if(e.origins.size()<12)e.origins.add(source+" · ESD command "+i);}
        }
    }
    String missingOriginalIds(){
        StringBuilder out=new StringBuilder();
        for(int id=0;id<41;id++)if(!entries.containsKey(id)||entries.get(id).origins.isEmpty()){
            if(out.length()>0)out.append(", ");out.append(id);
        }
        return out.length()==0?"none":out.toString();
    }
    int verifiedOriginalIds(){int count=0;for(Entry e:entries.values())if(e.id>=0&&e.id<41&&!e.origins.isEmpty())count++;return count;}
    // Only dedicated achievement/trophy tables are eligible; never use item or menu
    // text just because its numeric row ID happens to match.
    static int textKind(String filename){
        String f=filename.toLowerCase(Locale.ROOT);
        if(!f.endsWith(".fmg"))return 0;
        String stem=f.substring(0,f.length()-4).replaceAll("[ _-]","");
        if(stem.equals("実績名")||stem.equals("トロフィー名"))return 1;
        if(stem.equals("実績説明")||stem.equals("トロフィー説明"))return 2;
        if(!stem.startsWith("achievement")&&!stem.startsWith("trophy")&&!stem.startsWith("trophies"))return 0;
        if(stem.matches("(achievement[s]?|trophy|trophies)(name[s]?|title[s]?)"))return 1;
        if(stem.matches("(achievement[s]?|trophy|trophies)(description[s]?|desc[s]?|detail[s]?)"))return 2;
        return 0;
    }
    static Map<Integer,String> textRows(byte[] raw){
        Map<Integer,String> out=new HashMap<>();
        if(!ItemNameTable.headerValid(raw))return out;
        ByteBuffer b=ByteBuffer.wrap(raw).order(raw[1]==1?ByteOrder.BIG_ENDIAN:ByteOrder.LITTLE_ENDIAN);
        int size=b.getInt(4),groups=b.getInt(12),count=b.getInt(16),table=b.getInt(20);
        long payload=table+4L*count,seen=0;
        for(int i=0;i<groups;i++){
            int p=28+12*i,index=b.getInt(p),first=b.getInt(p+4),last=b.getInt(p+8);
            long n=(long)last-first+1;
            if(first<0||n<=0||index<0||index+n>count||(seen+=n)>count){out.clear();return out;}
            for(int j=0;j<n;j++){
                int begin=b.getInt(table+4*(index+j)),end=begin;
                if(begin<payload||begin>=size-1||(begin&1)!=0)continue;
                while(end+1<size&&end-begin<=MAX_TEXT*2&&(raw[end]!=0||raw[end+1]!=0))end+=2;
                if(end+1>=size||end-begin>MAX_TEXT*2||end==begin)continue;
                String v=new String(raw,begin,end-begin,raw[1]==1?java.nio.charset.StandardCharsets.UTF_16BE:java.nio.charset.StandardCharsets.UTF_16LE).trim();
                if(!v.isEmpty()&&out.size()<MAX_IDS)out.put(first+j,v);
            }
        }
        return out;
    }
    void metadata(byte[] raw,int kind,String source){
        if(kind!=1&&kind!=2)return;
        Map<Integer,String> rows=textRows(raw);
        if(rows.isEmpty())return;
        textTables++;
        for(Map.Entry<Integer,String> row:rows.entrySet()){
            Entry e=entry(row.getKey());if(e==null)continue;
            if(kind==1&&e.name.isEmpty())e.name=row.getValue();
            if(kind==2&&e.description.isEmpty())e.description=row.getValue();
            if(e.textSource.isEmpty())e.textSource=source;
        }
    }
}

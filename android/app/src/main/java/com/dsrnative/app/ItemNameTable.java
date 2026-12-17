package com.dsrnative.app;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.util.HashMap;
import java.util.Locale;
import java.util.Map;

/** Bounded DS1 FMG decoder. No Android or native runtime dependency. */
final class ItemNameTable {
    private static final int MAX_BYTES=8*1024*1024, MAX_ENTRIES=32000;
    static boolean headerValid(byte[] raw){
        if(raw==null||raw.length<28||raw.length>MAX_BYTES||
           raw[0]!=0||(raw[1]!=0&&raw[1]!=1)||raw[2]!=1||raw[3]!=0)return false;
        ByteBuffer b=buffer(raw);
        int size=b.getInt(4),groups=b.getInt(12),count=b.getInt(16),offset=b.getInt(20);
        return size>=28&&size<=raw.length&&groups>=0&&groups<=MAX_ENTRIES&&
            count>=0&&count<=MAX_ENTRIES&&offset>=28&&
            28L+12L*groups<=offset&&offset+4L*count<=size;
    }
    private static ByteBuffer buffer(byte[] raw){
        return ByteBuffer.wrap(raw).order(raw[1]==1?ByteOrder.BIG_ENDIAN:ByteOrder.LITTLE_ENDIAN);
    }
    static boolean validName(String name){
        if(name==null||name.isEmpty()||name.length()>256)return false;
        for(int i=0;i<name.length();i++)if(Character.isISOControl(name.charAt(i)))return false;
        return !name.matches("(?i)\\?(Weapon|Protector|Accessory|Goods|Item|Npc)Name\\?");
    }
    static String category(int packed){
        switch(packed>>>28){
            case 0:return "weapon";
            case 1:return "protector";
            case 2:return "accessory";
            case 4:return "goods";
            default:return null;
        }
    }
    static boolean matchesFile(String type,String filename){
        String f=filename.toLowerCase(Locale.ROOT);
        if(!f.endsWith(".fmg"))return false;
        String stem=f.substring(0,f.length()-4).replace("_","").replace(" ","");
        switch(type){
            case "npc":return stem.equals("npc名")||stem.equals("titlecharacters")||stem.equals("characters")||alias(stem,"npc","character","char");
            case "goods":return stem.equals("アイテム名")||alias(stem,"goods","item","items");
            case "weapon":return stem.equals("武器名")||alias(stem,"weapon","weapons");
            case "protector":return stem.equals("防具名")||alias(stem,"armor","armour","protector");
            case "accessory":return stem.equals("アクセサリ名")||alias(stem,"ring","rings","accessory");
            default:return false;
        }
    }
    private static boolean alias(String stem,String... prefixes){
        for(String p:prefixes)if(stem.equals(p+"name")||stem.equals(p+"names"))return true;
        return false;
    }
    static Map<Integer,String> decode(byte[] raw){
        Map<Integer,String> out=new HashMap<>();
        if(!headerValid(raw))return out;
        ByteBuffer b=buffer(raw);
        int size=b.getInt(4),groups=b.getInt(12),count=b.getInt(16),offset=b.getInt(20);
        long payload=offset+4L*count,visited=0;
        for(int i=0;i<groups;i++){
            int p=28+i*12,index=b.getInt(p),first=b.getInt(p+4),last=b.getInt(p+8);
            long n=(long)last-first+1;
            if(index<0||first<0||last>0xfffffff||n<=0||index+n>count||
               (visited+=n)>count){out.clear();return out;}
            for(int j=0;j<n;j++){
                int begin=b.getInt(offset+(index+j)*4);
                if(begin<payload||begin>=size-1||(begin&1)!=0)continue;
                int end=begin;
                while(end+1<size&&end-begin<=512&&(raw[end]!=0||raw[end+1]!=0))end+=2;
                if(end+1>=size||end-begin>512||end==begin)continue;
                String name=new String(raw,begin,end-begin,raw[1]==1?StandardCharsets.UTF_16BE:StandardCharsets.UTF_16LE).trim();
                if(validName(name))out.put(first+j,name);
            }
        }
        return out;
    }
}

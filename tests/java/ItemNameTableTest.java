package com.dsrnative.app;
import java.nio.*;
import java.nio.charset.StandardCharsets;
import java.util.*;
/** Standalone regression test: javac -d /tmp/fmg ItemNameTable.java ItemNameTableTest.java; java -cp /tmp/fmg com.dsrnative.app.ItemNameTableTest */
public final class ItemNameTableTest {
    static int checks;
    static void check(boolean ok){ checks++; if(!ok)throw new AssertionError("check "+checks); }
    static byte[] fixture(boolean big,int id,String name){
        byte[] str=name.getBytes(big?StandardCharsets.UTF_16BE:StandardCharsets.UTF_16LE);
        ByteBuffer b=ByteBuffer.allocate(46+str.length).order(big?ByteOrder.BIG_ENDIAN:ByteOrder.LITTLE_ENDIAN);
        b.put(new byte[]{0,(byte)(big?1:0),1,0}).putInt(b.capacity()).putInt(big?0x01000000:1);
        b.putInt(1).putInt(1).putInt(40).putInt(0);
        b.putInt(0).putInt(id).putInt(id).putInt(44).put(str).putShort((short)0);
        return b.array();
    }
    public static void main(String[] args){
        for(boolean big:new boolean[]{false,true}){
            byte[] a=fixture(big,1200003,"Equipamento +3"),b=fixture(big,1200003,"Anel de proteção"),c=fixture(big,1200003,"Chave da região");
            check("Equipamento +3".equals(ItemNameTable.decode(a).get(1200003)));
            check("Anel de proteção".equals(ItemNameTable.decode(b).get(1200003)));
            check("Chave da região".equals(ItemNameTable.decode(c).get(1200003)));
            check(!ItemNameTable.decode(a).containsKey(1200000));
            check(ItemNameTable.decode(Arrays.copyOf(a,a.length-1)).isEmpty());
            ByteBuffer.wrap(a).order(big?ByteOrder.BIG_ENDIAN:ByteOrder.LITTLE_ENDIAN).putInt(40,12);
            check(ItemNameTable.decode(a).isEmpty());
            check(ItemNameTable.decode(fixture(big,1,"?WeaponName?")).isEmpty());
        }
        check("weapon".equals(ItemNameTable.category(0x0000000a)));
        check("protector".equals(ItemNameTable.category(0x1000000a)));
        check("accessory".equals(ItemNameTable.category(0x2000000a)));
        check("goods".equals(ItemNameTable.category(0x4000000a)));
        check(ItemNameTable.category(0x3000000a)==null);
        check(ItemNameTable.matchesFile("weapon","Weapon_name_.fmg"));
        check(ItemNameTable.matchesFile("protector","ArmorNames.fmg"));
        check(ItemNameTable.matchesFile("accessory","RingNames.fmg"));
        check(ItemNameTable.matchesFile("goods","Item_name_.fmg"));
        check(!ItemNameTable.matchesFile("goods","ItemDescription.fmg"));
        check(!ItemNameTable.matchesFile("accessory","ArmorNames.fmg"));
        Random random=new Random(1234);
        for(int i=0;i<1000;i++){byte[] raw=new byte[random.nextInt(256)];random.nextBytes(raw);ItemNameTable.decode(raw);}
        System.out.println(checks+" checks and 1000 malformed inputs passed");
    }
}

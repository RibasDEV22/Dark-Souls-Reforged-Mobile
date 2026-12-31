package com.dsrnative.app;
import java.nio.*;
import java.util.*;

public final class EntityLabMetadataTest {
    static void check(boolean v){if(!v)throw new AssertionError();}
    // Synthetic DS1 EMEVD, no game data: a literal or parameterized boss bar.
    static byte[] event(boolean deferred,boolean conflicting){
        int events=deferred?2:1,ins=deferred||conflicting?2:1,params=deferred?2:0;
        int eo=84,io=eo+events*28,po=io+ins*24,ao=po+params*20;
        int al=deferred?28:conflicting?24:12;
        byte[] raw=new byte[ao+al];ByteBuffer b=ByteBuffer.wrap(raw).order(ByteOrder.LITTLE_ENDIAN);
        raw[0]='E';raw[1]='V';raw[2]='D';b.putInt(8,0xcc).putInt(12,raw.length);
        b.putInt(16,events).putInt(20,eo).putInt(24,ins).putInt(28,io);
        b.putInt(48,params).putInt(52,po).putInt(64,al).putInt(68,ao);
        b.putInt(eo,99).putInt(eo+4,conflicting?2:1).putInt(eo+8,0).putInt(eo+12,params).putInt(eo+16,0);
        b.putInt(io,2003).putInt(io+4,11).putInt(io+8,12).putInt(io+12,0);
        b.put(ao,(byte)1);b.putInt(ao+4,deferred?0:1234);b.putShort(ao+8,(short)0);b.putShort(ao+10,deferred?(short)0:(short)4321);
        if(deferred){
            b.putInt(eo+28,0).putInt(eo+32,1).putInt(eo+36,24);
            b.putInt(io+24,2000).putInt(io+28,0).putInt(io+32,16).putInt(io+36,12);
            b.putInt(ao+12,0).putInt(ao+16,99).putInt(ao+20,1234).putInt(ao+24,4321);
            b.putInt(po,0).putInt(po+4,4).putInt(po+8,0).putInt(po+12,4);
            b.putInt(po+20,0).putInt(po+24,10).putInt(po+28,4).putInt(po+32,2);
        }else if(conflicting){
            b.putInt(io+24,2003).putInt(io+28,11).putInt(io+32,12).putInt(io+36,12);
            b.put(ao+12,(byte)1);b.putInt(ao+16,1234);b.putShort(ao+20,(short)0);b.putShort(ao+22,(short)4444);
        }
        return raw;
    }
    public static void main(String[] args){
        check(EntityLabMetadata.category(0,false)==EntityLabMetadata.COMMON);
        check(EntityLabMetadata.category(1,false)==EntityLabMetadata.BOSS);
        check(EntityLabMetadata.category(4,false)==EntityLabMetadata.MINIBOSS);
        check(EntityLabMetadata.category(2,false)==EntityLabMetadata.OTHER);
        check(EntityLabMetadata.category(-1,false)==EntityLabMetadata.UNKNOWN);
        check(EntityLabMetadata.category(0,true)==EntityLabMetadata.BOSS);
        check(EntityLabMetadata.readBossBars(event(false,false)).get(1234)==4321);
        check(EntityLabMetadata.readBossBars(event(true,false)).get(1234)==4321);
        check(EntityLabMetadata.readBossBars(event(false,true)).get(1234)==0);
        byte[] broken=event(false,false);ByteBuffer.wrap(broken).order(ByteOrder.LITTLE_ENDIAN).putInt(20,999999);
        check(EntityLabMetadata.readBossBars(broken).isEmpty());
        EntityLabMetadata meta=new EntityLabMetadata();
        int map=0x0a010000;
        meta.params.put(250020,new EntityLabMetadata.Npc(0,0,0,"c2500_0006"));
        EntityLabMetadata.Display normal=meta.resolve("c2500",250020,map,1234,0,-1,-1,"");
        check(normal.name.equals("Hollow")&&normal.category==EntityLabMetadata.COMMON);
        meta.params.put(6520,new EntityLabMetadata.Npc(652,2,0,""));
        meta.names.put(652,"NPC de teste");
        check(meta.resolve("c0000",6520,map,11,0,-1,-1,"").name.equals("NPC de teste"));
        check(meta.resolve("c0000",6520,map,11,0,-1,-1,"Nome nativo").name.equals("Nome nativo"));
        meta.bossBars.put(EntityLabMetadata.key(map,1234),4321);meta.names.put(4321,"Boss de teste");
        check(meta.resolve("c5390",539000,map,1234,0,0,-1,"").name.equals("Boss de teste"));
        check(meta.resolve("c5390",539000,map,1234,0,0,-1,"").category==EntityLabMetadata.BOSS);
        check(meta.resolve("c5390",539000,0x0a020000,1234,0,0,-1,"").category==EntityLabMetadata.COMMON);
        check(meta.resolve("c2250",225000,map,12,0,1,-1,"").category==EntityLabMetadata.BOSS);
        check(meta.resolve("c2250",225001,map,12,0,0,-1,"").category==EntityLabMetadata.COMMON);
        check(meta.resolve("c2250",225002,map,12,0,4,-1,"").category==EntityLabMetadata.MINIBOSS);
        check(meta.resolve("c2792",279200,map,12,0,0,1,"").category==EntityLabMetadata.MINIBOSS);
        check(meta.resolve("c2792",279201,map,12,0,0,0,"").category==EntityLabMetadata.COMMON);
        check(ItemNameTable.matchesFile("npc","NPC名.fmg"));
        check(ItemNameTable.matchesFile("npc","Title_Characters.fmg"));
        check(!ItemNameTable.matchesFile("npc","Title_Locations.fmg"));
        System.out.println("EntityLabMetadataTest PASS");
    }
}

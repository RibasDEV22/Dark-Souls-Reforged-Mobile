package com.dsrnative.app;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;
public final class AchievementCatalogTest {
    static void check(boolean b){if(!b)throw new AssertionError();}
    static byte[] fixture(){
        byte[] raw=new byte[168];ByteBuffer b=ByteBuffer.wrap(raw).order(ByteOrder.LITTLE_ENDIAN);
        b.put(0,(byte)'E');b.put(1,(byte)'V');b.put(2,(byte)'D');b.putInt(8,0xcc);b.putInt(12,168);
        b.putInt(16,1);b.putInt(20,84);b.putInt(24,2);b.putInt(28,112);
        b.putInt(48,0);b.putInt(52,168);b.putInt(64,8);b.putInt(68,160);
        b.putInt(84,991);b.putInt(88,2);b.putInt(92,0);b.putInt(100,-1);
        for(int p:new int[]{112,136}){b.putInt(p,2003);b.putInt(p+4,28);b.putInt(p+8,4);b.putInt(p+12,p==112?0:4);b.putInt(p+16,-1);}
        b.putInt(160,79);b.putInt(164,79);return raw;
    }
    static byte[] talkFixture(int id){
        byte[] raw=new byte[250];ByteBuffer b=ByteBuffer.wrap(raw).order(ByteOrder.LITTLE_ENDIAN);
        b.put(0,(byte)'f');b.put(1,(byte)'S');b.put(2,(byte)'S');b.put(3,(byte)'L');
        b.putInt(4,1);b.putInt(8,1);b.putInt(12,1);b.putInt(16,84);b.putInt(20,142);
        b.putInt(24,6);b.putInt(28,44);b.putInt(32,1);b.putInt(36,16);b.putInt(40,1);b.putInt(44,36);b.putInt(48,1);
        b.putInt(52,28);b.putInt(56,0);b.putInt(60,16);b.putInt(64,1);b.putInt(68,8);b.putInt(72,1);
        int p=108+44+16+36;b.putInt(p,1);b.putInt(p+4,51);b.putInt(p+8,112);b.putInt(p+12,1);
        b.putInt(220,120);b.putInt(224,2);b.put(228,(byte)(64+id));b.put(229,(byte)0xa1);
        return raw;
    }
    static byte[] paramFixture(int direct,int group){
        byte[] raw=new byte[60+0xe0];ByteBuffer p=ByteBuffer.wrap(raw).order(ByteOrder.LITTLE_ENDIAN);
        p.putInt(0,raw.length);p.putShort(10,(short)1);p.putInt(48,123);p.putInt(52,60);
        p.putShort(60+0xda,(short)direct);p.putShort(60+0xd8,(short)group);return raw;
    }
    public static void main(String[] args){
        AchievementCatalog c=new AchievementCatalog();c.events(fixture(),"event/test.emevd");
        check(c.eventFiles==1&&c.entries.size()==1&&c.entries.containsKey(79));
        check(c.entries.get(79).name.isEmpty()&&c.entries.get(79).description.isEmpty());
        byte[] malformed=fixture();ByteBuffer.wrap(malformed).order(ByteOrder.LITTLE_ENDIAN).putInt(92,Integer.MAX_VALUE);
        c.events(malformed,"bad");check(c.rejectedFiles==1&&c.entries.size()==1);
        check(AchievementCatalog.textKind("AchievementName.fmg")==1);
        check(AchievementCatalog.textKind("TrophyDescription.fmg")==2);
        check(AchievementCatalog.textKind("GoodsName.fmg")==0);
        c.talk(talkFixture(15),"script/talk/test.esd");
        check(c.esdFiles==1&&c.entries.containsKey(15)&&c.entries.get(15).origins.size()==1);
        byte[] broken=talkFixture(16);broken[229]=0;
        c.talk(broken,"bad expression");check(c.unresolvedEsd==1&&!c.entries.containsKey(16));
        AchievementCatalog nativeCatalog=new AchievementCatalog();
        nativeCatalog.equipment(paramFixture(19,5),"EQUIP_PARAM_WEAPON_ST","synthetic");
        check(nativeCatalog.entries.containsKey(19)&&nativeCatalog.entries.containsKey(3));
        check(nativeCatalog.verifiedOriginalIds()==2&&nativeCatalog.missingOriginalIds().startsWith("0, 1, 2, 4"));
        check(c.eventRefs==2&&c.esdRefs==1);
        nativeCatalog.equipment(paramFixture(-1,-1),"EQUIP_PARAM_WEAPON_ST","no award");
        check(nativeCatalog.entries.size()==2);
        nativeCatalog.equipment(paramFixture(41,-1),"EQUIP_PARAM_WEAPON_ST","invalid award");
        check(!nativeCatalog.entries.containsKey(41));
        System.out.println("AchievementCatalog checks passed");
    }
}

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
    public static void main(String[] args){
        AchievementCatalog c=new AchievementCatalog();c.events(fixture(),"event/test.emevd");
        check(c.eventFiles==1&&c.entries.size()==1&&c.entries.containsKey(79));
        check(c.entries.get(79).name.isEmpty()&&c.entries.get(79).description.isEmpty());
        byte[] malformed=fixture();ByteBuffer.wrap(malformed).order(ByteOrder.LITTLE_ENDIAN).putInt(92,Integer.MAX_VALUE);
        c.events(malformed,"bad");check(c.rejectedFiles==1&&c.entries.size()==1);
        check(AchievementCatalog.textKind("AchievementName.fmg")==1);
        check(AchievementCatalog.textKind("TrophyDescription.fmg")==2);
        check(AchievementCatalog.textKind("GoodsName.fmg")==0);
        System.out.println("AchievementCatalog checks passed");
    }
}

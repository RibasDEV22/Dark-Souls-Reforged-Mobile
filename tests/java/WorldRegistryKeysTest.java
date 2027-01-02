package com.dsrnative.app;

import java.util.HashSet;
import java.util.Random;
import java.util.Set;

public final class WorldRegistryKeysTest {
    private static void check(boolean ok){if(!ok)throw new AssertionError("world key identity changed");}

    public static void main(String[] args){
        Random random=new Random(42);
        for(int round=0;round<120;round++){
            int[] sample=new int[2+512*10];
            Set<String> reference=new HashSet<>();
            WorldRegistryKeys keys=WorldRegistryKeys.start();
            for(int i=2;i<sample.length;i+=10){
                int from=i>2&&random.nextInt(5)==0?2+random.nextInt((i-2)/10)*10:-1;
                for(int n:new int[]{0,1,2,3,8})sample[i+n]=from<0?random.nextInt():sample[from+n];
                String identity=sample[i]+":"+sample[i+1]+":"+sample[i+2]+":"+
                    sample[i+3]+":"+sample[i+8];
                check(keys.add(sample,i)==reference.add(identity));
            }
        }
        int[] same={0,0,17,23,31,41,1,2,3,4,51,7,17,23,31,41,9,8,7,6,51,5};
        WorldRegistryKeys keys=WorldRegistryKeys.start();
        check(keys.add(same,2));
        check(!keys.add(same,12)); // differences outside the five identity words are irrelevant
        check(WorldRegistryKeys.start().add(same,12)); // next sample starts empty
        System.out.println("World registry exact identity: PASS");
    }
}

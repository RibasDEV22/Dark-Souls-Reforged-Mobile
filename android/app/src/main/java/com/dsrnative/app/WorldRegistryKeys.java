package com.dsrnative.app;

import java.util.Arrays;

/** Allocation-free identity checks for one validated world-registry sample. */
final class WorldRegistryKeys {
    private static final int SIZE=1024, MASK=SIZE-1;
    private static final ThreadLocal<WorldRegistryKeys> CURRENT=ThreadLocal.withInitial(WorldRegistryKeys::new);
    private final int[] slots=new int[SIZE]; // sample index + 1; zero means empty

    private WorldRegistryKeys() {}

    static WorldRegistryKeys start(){
        WorldRegistryKeys keys=CURRENT.get();
        Arrays.fill(keys.slots,0);
        return keys;
    }

    /** Identity matches the original entity:event:type:flag:activation tuple exactly. */
    boolean add(int[] data,int at){
        int hash=0x9e3779b9;
        hash=(hash^data[at])*0x85ebca6b;
        hash=(hash^data[at+1])*0x85ebca6b;
        hash=(hash^data[at+2])*0x85ebca6b;
        hash=(hash^data[at+3])*0x85ebca6b;
        hash=(hash^data[at+8])*0x85ebca6b;
        int slot=(hash^(hash>>>16))&MASK;
        while(slots[slot]!=0){
            int old=slots[slot]-1;
            if(data[old]==data[at]&&data[old+1]==data[at+1]&&
               data[old+2]==data[at+2]&&data[old+3]==data[at+3]&&
               data[old+8]==data[at+8])return false;
            slot=(slot+1)&MASK;
        }
        slots[slot]=at+1;
        return true;
    }
}

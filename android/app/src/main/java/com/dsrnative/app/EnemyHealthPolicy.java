package com.dsrnative.app;

import java.util.HashMap;
import java.util.Map;

/** Portable candidate state; no guest addresses and no gameplay writes. */
final class EnemyHealthPolicy {
    static final int MAX=128, HEADER=3, WORDS=4;
    static boolean valid(int[] v){
        if(v==null||v.length<HEADER||(v.length-HEADER)%WORDS!=0||
           (v.length-HEADER)/WORDS>MAX||v[0]<=0||v[1]<0||v[1]>4096||
           v[2]<0||v[2]>v[1]||v[1]-v[2]!=(v.length-HEADER)/WORDS)return false;
        int prev=-1;
        for(int i=HEADER;i<v.length;i+=WORDS){
            int k=v[i],id=v[i+1],hp=v[i+2],max=v[i+3];
            if(k<=prev||k>=(29<<11)||id<0||max<=0||max>10000000||hp<0||hp>max)return false;
            prev=k;
        }
        return true;
    }
    static int[] compare(int[] local,int[] host){
        if(!valid(local)||!valid(host)||local[0]!=host[0])return new int[0];
        Map<Integer,Integer> rows=new HashMap<>();
        for(int i=HEADER;i<local.length;i+=WORDS)rows.put(local[i],i);
        int matched=0,missing=0,hpDiff=0,lifeDiff=0,identityConflict=0,dead=0;
        for(int i=HEADER;i<host.length;i+=WORDS){
            if(host[i+2]==0)dead++;
            Integer j=rows.get(host[i]);
            if(j==null){missing++;continue;}
            if(host[i+1]!=local[j+1]||host[i+3]!=local[j+3]){identityConflict++;continue;}
            matched++;
            if(host[i+2]!=local[j+2])hpDiff++;
            if((host[i+2]==0)!=(local[j+2]==0))lifeDiff++;
        }
        return new int[]{matched,missing,hpDiff,lifeDiff,identityConflict,dead};
    }
}

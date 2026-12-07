package com.dsrnative.app;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

/** Host-authoritative state transport and developer-only nonfatal trial. */
final class EnemyHealthSync {
    private long nextPoll,seq,lastSeq,lastAt;
    private String hostLink;
    private int[] remote,local;
    private static void clearNative(){try{SettingsMenu.nativeEnemyHealthSubmit(null);}catch(UnsatisfiedLinkError ignored){}}
    void suspend(){nextPoll=lastSeq=lastAt=0;hostLink=null;remote=local=null;clearNative();}
    void maintainHostLink(String link){
        if(!java.util.Objects.equals(link,hostLink)){hostLink=link;lastSeq=lastAt=0;remote=null;clearNative();}
    }
    boolean due(long now){if(now<nextPoll)return false;nextPoll=now+1000;return true;}
    JSONObject sample(boolean host,String room,int map,int[] values,boolean developer)throws JSONException{
        local=EnemyHealthPolicy.valid(values)&&values[0]==map?values:null;
        if(!host&&(!developer||local==null))clearNative();
        if(!host||local==null)return null;
        JSONArray rows=new JSONArray();
        for(int v:local)rows.put(v);
        return new JSONObject().put("ehv",1).put("room",room).put("seq",++seq).put("data",rows).put("trial",developer);
    }
    private static Integer exactInt(Object x){
        if(!(x instanceof Integer)&&!(x instanceof Long))return null;
        long v=((Number)x).longValue();
        return v>=Integer.MIN_VALUE&&v<=Integer.MAX_VALUE?(int)v:null;
    }
    void accept(String link,int map,JSONObject message,long now,boolean developer){
        if(link==null||!link.equals(hostLink)||map<=0)return;
        Object s=message.opt("seq");
        if(!(s instanceof Integer)&&!(s instanceof Long))return;
        long revision=((Number)s).longValue();
        if(revision<=lastSeq)return;
        JSONArray a=message.optJSONArray("data");
        if(a==null||a.length()<3||a.length()>3+EnemyHealthPolicy.MAX*4)return;
        int[] data=new int[a.length()];
        for(int i=0;i<data.length;i++){Integer v=exactInt(a.opt(i));if(v==null)return;data[i]=v;}
        if(!EnemyHealthPolicy.valid(data)||data[0]!=map)return;
        remote=data;lastAt=now;lastSeq=revision;
        if(developer&&Boolean.TRUE.equals(message.opt("trial")))SettingsMenu.nativeEnemyHealthSubmit(data);
        else clearNative();
    }
    String report(boolean host,long now){
        String base="\nEntity HP V1 (shadow / dev trial) · ";
        if(local==null)return base+"aguardando catálogo";
        base+="NPCs observados "+local[1]+" · rejeitados "+local[2]+" · candidatos "+((local.length-3)/4);
        if(host)return base+" · revisão "+seq;
        if(remote==null||now-lastAt>2500)return base+" · aguardando host";
        int[] c=EnemyHealthPolicy.compare(local,remote);
        if(c.length==0)return base+" · mapa divergente";
        return base+" · pares "+c[0]+" · ausentes "+c[1]+" · HP divergente "+c[2]+
            " · vida/morte divergente "+c[3]+" · identidade/HP máximo conflitante "+c[4]+" · mortos host "+c[5];
    }
}

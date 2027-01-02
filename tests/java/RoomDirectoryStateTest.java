package com.dsrnative.app;

import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

public final class RoomDirectoryStateTest {
    private static void check(boolean ok,String reason){if(!ok)throw new AssertionError(reason);}
    private static void reject(Runnable f,String name){
        try{f.run();throw new AssertionError("accepted "+name);}catch(IllegalArgumentException expected){}
    }
    private static LinkedHashMap<String,String> rows(String... values){
        var result=new LinkedHashMap<String,String>();for(String id:values)result.put(id,id);return result;
    }
    public static void main(String[] args){
        var d=new RoomDirectoryState<String>();
        check(d.replace(1,rows("a","b","c")).equals(List.of("a","b","c")),"full");
        check(d.apply(1,2,Map.of("b","B"),List.of(),null).equals(List.of("a","B","c")),"value-only update");
        check(d.apply(2,5,Map.of("d","D"),List.of("a"),List.of("d","c","b")).equals(List.of("D","c","B")),"skip revisions/remove/add/order");
        check(d.apply(5,6,Map.of(),List.of(),List.of("b","d","c")).equals(List.of("B","D","c")),"reorder");
        List<String> before=d.values();
        reject(()->d.apply(5,7,Map.of(),List.of(),null),"stale base");
        reject(()->d.apply(6,6,Map.of(),List.of(),null),"stale revision");
        reject(()->d.apply(6,7,Map.of(),List.of("b","b"),null),"duplicate remove");
        reject(()->d.apply(6,7,Map.of("b","new"),List.of("b"),List.of("d","c","b")),"remove/upsert overlap");
        reject(()->d.apply(6,7,Map.of(),List.of("unknown"),null),"unknown remove");
        reject(()->d.apply(6,7,Map.of("e","E"),List.of(),null),"membership without order");
        reject(()->d.apply(6,7,Map.of(),List.of(),List.of("b","b","c")),"duplicate order");
        reject(()->d.apply(6,7,Map.of(),List.of(),List.of("b","d","missing")),"unknown order");
        reject(()->d.apply(6,7,Map.of("","empty"),List.of(),null),"empty ID");
        reject(()->d.replace(5,rows("old")),"stale full");
        var large=new LinkedHashMap<String,String>();for(int i=0;i<601;i++)large.put("id-"+i,"v");
        reject(()->d.replace(7,large),"large full");
        reject(()->d.apply(6,7,large,List.of(),null),"large delta");
        check(d.revision()==6&&d.values().equals(before),"all malformed updates atomic");
        d.values().clear();check(d.values().equals(before),"no mutable alias");
        check(d.replace(6,rows("b","d","c")).equals(List.of("b","d","c")),"explicit same-revision resync");
        d.reset();check(d.revision()==-1&&d.values().isEmpty(),"connection reset");
        reject(()->d.apply(6,7,Map.of(),List.of(),null),"old delta on reconnect");
        check(d.replace(1,rows("new")).equals(List.of("new")),"new process revision");
        for(Object bad:new Object[]{null,"1",0,-1,1.25,Double.NaN,Double.POSITIVE_INFINITY,9007199254740992L})
            reject(()->RoomDirectoryState.revision(bad),"non-integer/unsafe revision");
        check(RoomDirectoryState.revision(1L)==1,"numeric revision");
        System.out.println("Room directory: snapshot, delta, ordering, atomic malformed/oversized rejection, resync and reconnect passed");
    }
}

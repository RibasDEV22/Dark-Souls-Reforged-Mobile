package com.dsrnative.app;

import java.util.ArrayList;
import java.util.HashSet;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.Set;

/** Main-looper owned, revisioned room directory. Validate a whole update
 * before publishing it; invalid deltas cannot partially mutate the UI baseline. */
final class RoomDirectoryState<T> {
    static final int LIMIT=600;
    private static final long MAX_REV=9_007_199_254_740_991L;
    private LinkedHashMap<String,T> rows=new LinkedHashMap<>();
    private long revision=-1;

    static boolean validId(String id){return id!=null&&!id.isEmpty()&&id.length()<=128;}
    static long revision(Object value){
        if(!(value instanceof Number))throw new IllegalArgumentException("directory revision type");
        double n=((Number)value).doubleValue();
        if(!Double.isFinite(n)||n!=Math.rint(n)||n<1||n>MAX_REV)
            throw new IllegalArgumentException("directory revision range");
        return (long)n;
    }
    long revision(){return revision;}
    List<T> values(){return new ArrayList<>(rows.values());}
    void reset(){rows.clear();revision=-1;}
    private static <T> void requireRows(Map<String,T> input){
        if(input==null||input.size()>LIMIT)throw new IllegalArgumentException("oversized directory");
        for(Map.Entry<String,T> e:input.entrySet())
            if(!validId(e.getKey())||e.getValue()==null)throw new IllegalArgumentException("invalid directory row");
    }
    List<T> replace(long next,Map<String,T> snapshot){
        if(next<1||next>MAX_REV||next<revision)throw new IllegalArgumentException("stale directory snapshot");
        requireRows(snapshot);
        rows=new LinkedHashMap<>(snapshot);revision=next;
        return values();
    }
    List<T> apply(long base,long next,Map<String,T> upserts,List<String> remove,List<String> order){
        if(revision<1||base!=revision||next<=base||next>MAX_REV)
            throw new IllegalArgumentException("directory revision mismatch");
        requireRows(upserts);
        if(remove==null||remove.size()>LIMIT||order!=null&&order.size()>LIMIT)
            throw new IllegalArgumentException("oversized directory delta");
        LinkedHashMap<String,T> copy=new LinkedHashMap<>(rows);
        boolean membershipChanged=!remove.isEmpty();
        Set<String> removed=new HashSet<>();
        for(String id:remove){
            if(!validId(id)||!removed.add(id)||upserts.containsKey(id)||copy.remove(id)==null)
                throw new IllegalArgumentException("invalid directory removal");
        }
        for(Map.Entry<String,T> e:upserts.entrySet()){
            if(!copy.containsKey(e.getKey()))membershipChanged=true;
            copy.put(e.getKey(),e.getValue());
        }
        if(copy.size()>LIMIT)throw new IllegalArgumentException("oversized directory");
        if(order!=null){
            if(order.size()!=copy.size())throw new IllegalArgumentException("invalid directory order");
            LinkedHashMap<String,T> ordered=new LinkedHashMap<>();
            for(String id:order){
                T row=copy.get(id);
                if(!validId(id)||row==null||ordered.put(id,row)!=null)
                    throw new IllegalArgumentException("invalid ordered room");
            }
            copy=ordered;
        }else if(membershipChanged)throw new IllegalArgumentException("missing directory order");
        rows=copy;revision=next;
        return values();
    }
}

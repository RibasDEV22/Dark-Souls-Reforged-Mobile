package com.dsrnative.app;

import java.util.regex.Pattern;
import java.util.regex.Matcher;

/** CI run/attempt ordering. A commit distinguishes builds, but is not a version counter. */
final class UpdateBuild {
    private static final Pattern CI=Pattern.compile("0\\.1\\.([1-9][0-9]{0,17})\\.([1-9][0-9]{0,17})\\.[0-9a-f]{12}");
    private static final Pattern OLD=Pattern.compile("0\\.1\\.([0-9]{1,18})");
    private static final Pattern LOCAL=Pattern.compile("0\\.1\\.0\\.[A-Za-z0-9_-]{1,48}");
    private static long[] rank(String value,boolean installed){
        if(value==null)return null;
        Matcher m=CI.matcher(value);
        if(m.matches())return new long[]{Long.parseLong(m.group(1)),Long.parseLong(m.group(2))};
        if(installed){
            m=OLD.matcher(value);
            if(m.matches())return new long[]{Long.parseLong(m.group(1)),0};
            if(LOCAL.matcher(value).matches())return new long[]{0,0};
        }
        return null;
    }
    static boolean valid(String value){return rank(value,false)!=null;}
    static boolean newer(String candidate,String installed){
        long[] a=rank(candidate,false),b=rank(installed,true);
        return a!=null&&b!=null&&(a[0]>b[0]||(a[0]==b[0]&&a[1]>b[1]));
    }
}

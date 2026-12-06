package com.dsrnative.app;
public class UpdateBuildTest {
    static void check(boolean value){if(!value)throw new AssertionError();}
    public static void main(String[] args){
        String a="0.1.582.1.0123456789ab",b="0.1.583.1.0123456789ab",retry="0.1.582.2.0123456789ab";
        check(UpdateBuild.valid(a));check(UpdateBuild.newer(b,a));check(UpdateBuild.newer(retry,a));
        check(!UpdateBuild.newer(a,a));check(!UpdateBuild.newer(a,b));check(!UpdateBuild.newer(a,"0.1.582.1.aaaaaaaaaaaa"));
        check(UpdateBuild.newer(a,"0.1.581"));check(UpdateBuild.newer(a,"0.1.0.local"));
        check(!UpdateBuild.newer("0.1.582",a));check(!UpdateBuild.newer("0.1.9999999999999999999999.1.0123456789ab",a));
        check(!UpdateBuild.newer(a,"unknown"));
        System.out.println("UpdateBuild ordering OK");
    }
}

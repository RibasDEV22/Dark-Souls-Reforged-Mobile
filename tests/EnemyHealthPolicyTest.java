package com.dsrnative.app;
public final class EnemyHealthPolicyTest {
    private static void check(boolean ok){if(!ok)throw new AssertionError();}
    public static void main(String[] args){
        int[] a={1,2,0,0,11,90,100,1,12,0,100};
        int[] b={1,2,0,0,11,70,100,1,12,50,100};
        check(EnemyHealthPolicy.valid(a));
        int[] c=EnemyHealthPolicy.compare(a,b);
        check(c[0]==2&&c[2]==2&&c[3]==1);
        check(!EnemyHealthPolicy.valid(new int[]{1,2,0,0,11,90,100,0,12,0,100}));
        check(!EnemyHealthPolicy.valid(new int[]{1,1,0,0,11,101,100}));
        check(!EnemyHealthPolicy.valid(new int[]{1,2,0,0,11,90,100}));
        check(EnemyHealthPolicy.compare(a,new int[]{2,0,0}).length==0);
        check(EnemyHealthPolicy.compare(a,new int[]{1,1,0,0,99,90,100})[4]==1);
        check(EnemyHealthPolicy.compare(a,new int[]{1,1,0,2,99,90,100})[1]==1);
        check(EnemyHealthPolicy.valid(new int[]{1,1,1}));
        System.out.println("Enemy health policy OK");
    }
}

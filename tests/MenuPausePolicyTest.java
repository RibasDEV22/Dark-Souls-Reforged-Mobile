package com.dsrnative.app;

public final class MenuPausePolicyTest {
    private static void check(boolean actual,boolean expected,String message) {
        if(actual!=expected)throw new AssertionError(message);
    }
    public static void main(String[] args) {
        for(int mask=0;mask<32;mask++){
            boolean menu=(mask&1)!=0,updater=(mask&2)!=0,tab=(mask&4)!=0,
                    session=(mask&8)!=0,admission=(mask&16)!=0;
            boolean expected;
            if(session||admission)expected=false;
            else if(updater)expected=true;
            else expected=menu&&!tab;
            check(MenuPausePolicy.hold(menu,updater,tab,session,admission),expected,"pause mask "+mask);
            for(boolean experimental:new boolean[]{false,true})
                check(MenuPausePolicy.live(menu,updater,tab,session,admission,experimental),
                    experimental&&menu&&!updater&&!tab&&!session&&!admission,"live pause mask "+mask);
        }
        for(int stage=0;stage<=5;stage++){
            check(MenuPausePolicy.sessionActive(true,stage),true,"room "+stage);
            check(MenuPausePolicy.sessionActive(false,stage),stage==3||stage==4,"return "+stage);
        }
        System.out.println("Menu pause policy: all 108 cases passed");
    }
}

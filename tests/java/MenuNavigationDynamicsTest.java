package com.dsrnative.app;
public final class MenuNavigationDynamicsTest {
    static void check(boolean ok){if(!ok)throw new AssertionError();}
    static int token(int profile){return (1<<4)|(profile<<2)|3;}
    static int context(int serial,int kind,int profile){return (serial<<4)|(profile<<2)|kind;}
    public static void main(String[] args){
        check(MenuNavigationDynamics.isTap(0f,120,false,false));
        check(MenuNavigationDynamics.isTap(16f,750,false,false));
        check(!MenuNavigationDynamics.isTap(16.1f,120,false,false));
        check(!MenuNavigationDynamics.isTap(8f,751,false,false));
        check(!MenuNavigationDynamics.isTap(8f,120,true,false));
        check(!MenuNavigationDynamics.isTap(8f,120,false,true));
        int fullA=context(1,3,0),fullB=context(9,3,3);
        check(MenuNavigationDynamics.compatibleContext(fullA,fullB));
        check(MenuNavigationDynamics.compatibleContext(context(1,2,1),context(2,2,3)));
        check(!MenuNavigationDynamics.compatibleContext(context(1,2,2),context(2,2,1)));
        check(!MenuNavigationDynamics.compatibleContext(fullA,context(9,1,0)));
        MenuNavigationDynamics d=new MenuNavigationDynamics();
        d.begin(token(0),0,0,100);
        d.move(0,5,110);check(d.tick(110)==0);
        d.move(0,12,120);check(d.tick(120)==MenuNavigationDynamics.DOWN);
        d.move(0,140,140);check(d.tick(173)==MenuNavigationDynamics.DOWN);
        check(d.tick(174)==0);check(d.tick(250)==MenuNavigationDynamics.DOWN);
        d.move(0,90,260);check(d.tick(260)==0);check(d.tick(296)==MenuNavigationDynamics.UP);
        d.cancel();check(!d.active()&&d.tick(1000)==0);
        d.begin(token(1),0,0,1000);d.move(0,140,1020);check(!d.active());
        d.move(60,140,1040);check(d.tick(1040)==MenuNavigationDynamics.RIGHT);
        d.end(1041);check(d.tick(1200)==0);check(d.tick(1260)==0&&!d.active()); // release cannot invent a second tab step
        d.cancel();
        d.begin(token(2),0,0,2000);d.move(0,500,2010);check(d.tick(2010)==MenuNavigationDynamics.DOWN);
        d.end(2011);check(d.tick(2100)==0);check(d.tick(2160)==MenuNavigationDynamics.DOWN);
        check(d.tick(2300)==0);check(!d.active());
        d.begin(token(0),0,0,3000);d.move(0,400,3020);d.tick(3020);d.end(3021);
        int more=0;for(long t=3030;t<4200;t+=10){int old=d.held();int next=d.tick(t);if(old==0&&next!=0)more++;}
        check(more==3&&!d.active());
        // A grid can follow an L-shaped gesture without replaying old rows.
        d.begin(token(3),0,0,5000);d.move(0,20,5010);
        check(d.tick(5010)==MenuNavigationDynamics.DOWN);
        d.move(9,20,5020);d.move(24,20,5030); // exceed the 14 dp cross-axis hysteresis
        check(d.tick(5030)==0);check(d.tick(5066)==MenuNavigationDynamics.RIGHT);
        d.cancel();
        // A reversal built out of small movements cancels forward travel.
        d.begin(token(0),0,0,6000);d.move(0,25,6010);
        check(d.tick(6010)==MenuNavigationDynamics.DOWN);
        d.move(0,23,6020);d.move(0,16,6030); // exceed the 4 dp reversal threshold
        check(d.tick(6030)==0);d.move(0,10,6040);
        check(d.tick(6066)==MenuNavigationDynamics.UP);
        d.cancel();
        // A stationary finger cannot drain a long queue indefinitely.
        d.begin(token(0),0,0,7000);d.move(0,500,7010);d.tick(7010);
        check(d.tick(7200)==0);check(d.tick(7300)==MenuNavigationDynamics.DOWN);
        check(d.tick(7400)==0);check(d.tick(7500)==0&&!d.active());
    }
}

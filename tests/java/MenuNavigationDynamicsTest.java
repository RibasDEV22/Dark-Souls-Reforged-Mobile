package com.dsrnative.app;
public final class MenuNavigationDynamicsTest {
    static void check(boolean ok){if(!ok)throw new AssertionError();}
    static int token(int profile){return (1<<4)|(profile<<2)|3;}
    public static void main(String[] args){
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
        d.end(1041);check(d.tick(1200)==0);check(d.tick(1260)==MenuNavigationDynamics.RIGHT);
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
        d.move(9,20,5020);d.move(18,20,5030);
        check(d.tick(5030)==0);check(d.tick(5066)==MenuNavigationDynamics.RIGHT);
        d.cancel();
        // A reversal built out of small movements cancels forward travel.
        d.begin(token(0),0,0,6000);d.move(0,25,6010);
        check(d.tick(6010)==MenuNavigationDynamics.DOWN);
        d.move(0,23,6020);d.move(0,21,6030);
        check(d.tick(6030)==0);d.move(0,12,6040);
        check(d.tick(6066)==MenuNavigationDynamics.UP);
        d.cancel();
        // A stationary finger cannot drain a long queue indefinitely.
        d.begin(token(0),0,0,7000);d.move(0,500,7010);d.tick(7010);
        check(d.tick(7200)==0);check(d.tick(7300)==MenuNavigationDynamics.DOWN);
        check(d.tick(7400)==0);check(d.tick(7500)==0&&!d.active());
    }
}

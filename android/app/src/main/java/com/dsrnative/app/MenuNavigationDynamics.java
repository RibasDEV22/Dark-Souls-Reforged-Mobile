package com.dsrnative.app;

/** Distance-driven navigation; never changes the guest cursor or camera itself.
 * All time arguments use monotonic milliseconds. One pulse at a time, with a
 * neutral interval between pulses so the guest can see distinct button edges.
 */
final class MenuNavigationDynamics {
    static final int ADAPTIVE=0,TABS=1,DIALOG=2,GRID=3;
    static final int LEFT=1<<12,UP=1<<13,RIGHT=1<<14,DOWN=1<<15;
    static final float TAP_SLOP_DP=16f;
    static final long TAP_MAX_MS=750L;
    private static final int MAX_PENDING=12;

    static boolean isTap(float travelDp,long durationMs,boolean cancelled,boolean drawerTracking){
        return !cancelled&&!drawerTracking&&Float.isFinite(travelDp)&&travelDp>=0f&&
                durationMs>=0&&durationMs<=TAP_MAX_MS&&travelDp<=TAP_SLOP_DP;
    }

    // A native context serial can be republished while the same menu is
    // changing focus. Keep a held gesture only inside the same menu family;
    // changing into or out of a dialog always cancels it.
    static boolean compatibleContext(int owner,int live){
        if(owner==0||live==0)return false;
        int oldKind=owner&3,newKind=live&3;
        int oldProfile=(owner>>>2)&3,newProfile=(live>>>2)&3;
        return (oldKind==2||oldKind==3)&&newKind==oldKind&&
                (oldProfile==newProfile||(oldProfile!=DIALOG&&newProfile!=DIALOG));
    }
    private static final float DISTANCE_SCALE=0.6f;
    private int profile,axis,direction,pending,held;
    private float originX,originY,lastX,lastY,distance,speed,crossTravel,reverseTravel;
    private long lastMove,lastTick,releaseAt,nextAt;
    private boolean touching;

    void begin(int token,float x,float y,long now) {
        cancel();
        profile=(token>>>2)&3;
        touching=true;
        originX=lastX=x;originY=lastY=y;lastMove=lastTick=now;
    }
    void cancel() {
        axis=direction=pending=held=0; distance=speed=crossTravel=reverseTravel=0;
        lastMove=lastTick=releaseAt=nextAt=0; touching=false;
    }
    private boolean precise(){return profile==DIALOG||profile==TABS;}
    private float slop(){return precise()?10f:7f;}
    private float step(){
        if(profile==DIALOG)return 38f;
        if(profile==TABS)return 44f;
        if(profile==GRID)return 28f;
        return 30f-12f*Math.min(1f,speed/1000f);
    }
    private long gap(){
        if(precise())return 55;
        return 54-Math.round(18*Math.min(1f,speed/900f));
    }
    private long hold(){return precise()?70:54;}
    private void changeDirection(long now){
        pending=0;distance=speed=reverseTravel=0;
        if(held!=0){held=0;nextAt=Math.max(nextAt,now+36);}
        direction=0;
    }
    void move(float x,float y,long now){
        if(!touching)return;
        float dx=(x-lastX)*DISTANCE_SCALE,dy=(y-lastY)*DISTANCE_SCALE; // Android touch Y grows downward; follow the finger
        if(axis==0){
            float sx=(x-originX)*DISTANCE_SCALE,sy=(y-originY)*DISTANCE_SCALE;
            if(Math.max(Math.abs(sx),Math.abs(sy))<slop()){lastX=x;lastY=y;return;}
            axis=profile==TABS?1:(Math.abs(sx)>=Math.abs(sy)?1:2);
            dx=sx;dy=sy;
            if(profile==TABS&&Math.abs(sx)<slop()){lastX=x;lastY=y;axis=0;return;}
        }
        // A grid can turn a corner within a single gesture. Hysteresis
        // prevents diagonal jitter from alternating rows and columns.
        if(profile==GRID && direction!=0){
            float along=axis==1?dx:dy, across=axis==1?dy:dx;
            if(Math.abs(across)>Math.abs(along)*1.45f){
                if(crossTravel*across<0)crossTravel=0;
                crossTravel+=across;
            }else crossTravel=0;
            if(Math.abs(crossTravel)>=14f){
                float travel=crossTravel;
                changeDirection(now);
                axis=axis==1?2:1;crossTravel=0;
                if(axis==1)dx=travel;else dy=travel;
            }
        }
        float delta=axis==1?dx:dy;
        lastX=x;lastY=y;
        long dt=Math.max(1,now-lastMove);
        float raw=Math.min(2000f,Math.abs(delta)*1000f/Math.max(8,dt));
        lastMove=now;
        if(delta==0)return;
        int next=axis==1?(delta>0?RIGHT:LEFT):(delta>0?DOWN:UP);
        // Reversal travel has its own accumulator; leftover forward
        // distance cannot swallow a deliberate change of direction.
        if(direction!=0&&next!=direction){
            reverseTravel+=delta;
            if(Math.abs(reverseTravel)<4f)return;
            delta=reverseTravel;
            changeDirection(now);
        }else reverseTravel=0;
        // No lerp for discrete tabs/dialogs, adaptive EMA for fast list travel.
        speed=precise()?raw:speed+(raw-speed)*(1f-(float)Math.exp(-dt/35f));
        distance+=delta;
        float threshold=direction==0?slop():step();
        if(Math.abs(distance)<threshold)return;
        int sign=distance>0?1:-1;
        direction=axis==1?(sign>0?RIGHT:LEFT):(sign>0?DOWN:UP);
        float stride=step();
        int count=1+(int)((Math.abs(distance)-threshold)/stride);
        int cap=precise()?2:profile==GRID?4:MAX_PENDING;
        pending=Math.min(cap,pending+count);
        distance=sign*Math.max(0f,Math.min(stride-.01f,Math.abs(distance)-threshold-(count-1)*stride));
    }
    void end(long now){
        if(!touching)return;
        touching=false;distance=0;
        // Only already-earned steps, never a fling in a discrete game menu.
        // Bound the release tail, especially in dialogues and tabs.
        pending=Math.min(pending,precise()?1:profile==GRID?1:3);
        lastMove=now;
    }
    int tick(long now){
        long dt=Math.max(0,Math.min(100,now-lastTick));
        lastTick=now;
        if(!precise()&&now-lastMove>70)speed*=Math.exp(-dt/60f);
        // A stopped finger must not keep scrolling through a long queued
        // burst. A slow UI thread may retain at most one pending step.
        if(touching && now-lastMove>140)pending=Math.min(pending,1);
        if(held!=0&&now>=releaseAt){
            held=0;nextAt=now+gap();
            return 0; // even after a late frame, don't skip the release
        }
        if(held==0&&pending>0&&now>=nextAt){
            pending--;held=direction;releaseAt=now+hold();
        }
        return held;
    }
    int held(){return held;}
    boolean active(){return held!=0||pending!=0;}
}

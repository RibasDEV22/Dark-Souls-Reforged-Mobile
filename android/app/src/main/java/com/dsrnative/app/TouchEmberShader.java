package com.dsrnative.app;

import android.graphics.*;
import android.util.LruCache;

/** Ember response shaders for software and accelerated Canvas. Shaders are
 * rasterized at control size once; touch frames only composite cached images.
 * No timers, screen sampling, GPU context or extra full-screen pass. */
final class TouchEmberShader {
    private final LruCache<Bitmap,Bitmap> pressed=new LruCache<Bitmap,Bitmap>(8*1024*1024){
        @Override protected int sizeOf(Bitmap key,Bitmap b){return b.getAllocationByteCount();}
    };
    private final Paint paint=new Paint(Paint.ANTI_ALIAS_FLAG|Paint.FILTER_BITMAP_FLAG);
    private final RectF dest=new RectF();
    private Bitmap ring,flare,core;
    private static final int SIZE=192;
    /** A light-only overlay, masked by the source alpha, not a second opaque skin. */
    Bitmap pressed(Bitmap normal){
        Bitmap out=pressed.get(normal);if(out!=null)return out;
        try{
            int w=normal.getWidth(),h=normal.getHeight();
            if((long)w*h>1024*1024)return null;
            out=Bitmap.createBitmap(w,h,Bitmap.Config.ARGB_8888);
            Canvas c=new Canvas(out);Paint p=new Paint(Paint.ANTI_ALIAS_FLAG|Paint.FILTER_BITMAP_FLAG);
            p.setShader(new LinearGradient(w*.1f,0,w*.85f,h,
                    new int[]{0xADFFF0CF,0x35FFBB65,0x10E37A38,0x69D27734},
                    new float[]{0,.29f,.64f,1},Shader.TileMode.CLAMP));
            c.drawRect(0,0,w,h,p);
            p.setShader(new RadialGradient(w*.46f,h*.42f,Math.max(w,h)*.68f,
                    new int[]{0x30FFF2CB,0x00FFC46A,0x70F4B669,0x00E5883B},
                    new float[]{0,.54f,.82f,1},Shader.TileMode.CLAMP));
            c.drawRect(0,0,w,h,p);
            p.setShader(null);
            p.setXfermode(new PorterDuffXfermode(PorterDuff.Mode.DST_IN));
            c.drawBitmap(normal,0,0,p);
            pressed.put(normal,out);return out;
        }catch(RuntimeException|OutOfMemoryError e){return null;}
    }
    void clear(){pressed.evictAll();}
    void warm(){layer(0);layer(1);layer(2);}
    private final Paint plainPaint=new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Matrix plainMatrix=new Matrix();
    private final Shader plainGradient=new RadialGradient(.42f,.28f,.9f,new int[]{0x80FFD899,0x42BF702D,0x80A04A20},new float[]{0,.52f,1},Shader.TileMode.CLAMP);
    void plain(Canvas c,float x,float y,float w,float h,boolean round,float radius,float lit){
        dest.set(x-w/2,y-h/2,x+w/2,y+h/2);
        plainMatrix.setScale(w,h);plainMatrix.postTranslate(dest.left,dest.top);plainGradient.setLocalMatrix(plainMatrix);plainPaint.setShader(plainGradient);plainPaint.setAlpha(Math.round(255*lit));
        if(round)c.drawCircle(x,y,w/2,plainPaint);else c.drawRoundRect(dest,radius,radius,plainPaint);
    }
    private Bitmap layer(int type){
        Bitmap b=type==0?ring:type==1?flare:core;if(b!=null)return b;
        b=Bitmap.createBitmap(SIZE,SIZE,Bitmap.Config.ARGB_8888);Canvas c=new Canvas(b);c.scale(SIZE/200f,SIZE/200f);
        Paint p=new Paint(Paint.ANTI_ALIAS_FLAG);
        if(type==0){
            p.setShader(new RadialGradient(100,100,100,new int[]{0x00000000,0x00C45A20,0x35B45B22,0xD0F3AE54,0x65FFE2B3,0x00FFB34D},new float[]{0,.62f,.78f,.87f,.93f,1},Shader.TileMode.CLAMP));
            c.drawCircle(100,100,100,p);
            p.setShader(null);p.setStyle(Paint.Style.STROKE);p.setStrokeWidth(1.5f);p.setColor(0xA0D7A260);
            c.drawCircle(100,100,72,p);
            p.setStrokeWidth(.8f);p.setColor(0x55FFE6B8);c.drawCircle(100,100,67,p);
            for(int i=0;i<16;i++){
                c.save();c.rotate(i*22.5f,100,100);p.setColor(i%4==0?0xC0FFDB9C:0x65D89448);p.setStrokeWidth(i%4==0?2.5f:1.2f);
                c.drawLine(100,15,100,i%4==0?23:19,p);c.restore();
            }
        }else if(type==1){
            // Directional ember arc at 0 degrees; rotate the cached layer
            // toward the physical stick displacement, not the game camera.
            p.setShader(new SweepGradient(100,100,new int[]{0xFFFFE0A0,0xC0E78C32,0x00D85D20,0x00D85D20,0xC0E78C32,0xFFFFE0A0},new float[]{0,.07f,.20f,.80f,.93f,1}));
            p.setStyle(Paint.Style.STROKE);p.setStrokeWidth(5);c.drawCircle(100,100,92,p);
            p.setStrokeWidth(2);c.drawCircle(100,100,79,p);
        }else{
            p.setShader(new RadialGradient(84,76,107,new int[]{0x85FFF2D2,0x2BFFAD4A,0x05F6AE61,0xD0FFBD67,0x00E17A27},new float[]{0,.43f,.66f,.84f,1},Shader.TileMode.CLAMP));
            c.drawCircle(100,100,97,p);
            p.setShader(null);p.setColor(0xC0FFE1A1);p.setStyle(Paint.Style.STROKE);p.setStrokeWidth(2);c.drawCircle(100,100,86,p);
            p.setColor(0x80FFF4D8);p.setStrokeWidth(1.4f);c.drawArc(23,23,177,177,205,112,false,p);
            p.setColor(0x55F2A651);p.setStrokeWidth(1f);c.drawCircle(100,100,75,p);
        }
        if(type==0)ring=b;else if(type==1)flare=b;else core=b;
        return b;
    }
    private void draw(Canvas c,Bitmap b,float x,float y,float radius,int alpha){
        if(radius<=0||alpha<=0)return;
        dest.set(x-radius,y-radius,x+radius,y+radius);paint.setAlpha(Math.min(255,alpha));
        c.drawBitmap(b,null,dest,paint);
    }
    void joystick(Canvas c,float x,float y,float radius,float dx,float dy,int alpha){
        draw(c,layer(0),x,y,radius,alpha);
        float amount=Math.min(1f,(float)Math.sqrt(dx*dx+dy*dy)/Math.max(1,radius));
        if(amount<.05f)return;
        int save=c.save();c.rotate((float)Math.toDegrees(Math.atan2(dy,dx)),x,y);
        draw(c,layer(1),x,y,radius,Math.round(alpha*amount));c.restoreToCount(save);
    }
    private final ColorFilter speechTint = new PorterDuffColorFilter(0xFF78F5A0, PorterDuff.Mode.SRC_IN);
    void speechRing(Canvas c,float x,float y,float radius,int alpha){
        paint.setColorFilter(speechTint);
        draw(c,layer(0),x,y,radius,alpha);
        paint.setColorFilter(null);
    }
    void knob(Canvas c,float x,float y,float radius,int alpha){draw(c,layer(2),x,y,radius,alpha);}
}

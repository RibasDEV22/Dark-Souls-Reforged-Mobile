#version 450
precision mediump float;
layout(set=0,binding=0) uniform sampler2D lumaPair;
layout(set=0,binding=1) uniform sampler2D coarseField;
layout(push_constant) uniform Params {
    highp vec2 invOutput;
    highp vec2 invSource;
    highp vec2 cameraSeedPx;
    uint reverse;
    uint refine;
    uint useCamera;
    uint eco;
} pc;
layout(location=0) out vec4 outColor;
const highp float RANGE=96.0;
const highp float BIAS=128.0/255.0;
const highp float SCALE=96.0*255.0/127.0;
float readY(highp vec2 p,bool target) {
    vec2 y=textureLod(lumaPair,p,0.0).rg;
    return (target != (pc.reverse!=0u)) ? y.r : y.g;
}
bool inside(highp vec2 p) {
    return all(greaterThanEqual(p,vec2(0.0)))&&all(lessThanEqual(p,vec2(1.0)));
}
vec4 readPatch(highp vec2 p, highp vec2 o, bool target) {
    return vec4(readY(p+vec2(o.x,0),target),readY(p-vec2(o.x,0),target),
                readY(p+vec2(0,o.y),target),readY(p-vec2(0,o.y),target));
}
// FidelityFX Optical Flow v5 hierarchical SAD design reference (MIT).
// Scalar adaptation; no wave or proprietary packed integer operations.
float cost(highp vec2 p,highp vec2 d,highp vec2 o,float center,vec4 ref,float cutoff) {
    highp vec2 q=p-d*pc.invSource;
    if(!inside(q)) return 2.0;
    // Remaining contributions are nonnegative: stop if neither the
    // winner nor the relevant runner-up can be improved.
    highp float e=0.40*abs(readY(q,false)-center)+0.00007*length(d);
    if(e>cutoff) return 2.0;
    e+=0.15*(abs(readY(q+vec2(o.x,0),false)-ref.x)+
             abs(readY(q-vec2(o.x,0),false)-ref.y));
    if(e>cutoff) return 2.0;
    e+=0.15*(abs(readY(q+vec2(0,o.y),false)-ref.z)+
             abs(readY(q-vec2(0,o.y),false)-ref.w));
    return e;
}
void candidate(highp vec2 p, highp vec2 d, highp vec2 o, float center,
               vec4 ref,inout highp vec2 bestD,inout float best,inout float second) {
    d=clamp(d,vec2(-RANGE),vec2(RANGE));
    highp vec2 difference=d-bestD;
    highp float distance2=dot(difference,difference);
    if(distance2<0.0576) return;
    float e=cost(p,d,o,center,ref,distance2>9.0?max(best,second):best);
    if(e<best) {
        if(distance2>9.0) second=min(second,best);
        best=e;bestD=d;
    } else if(distance2>9.0) second=min(second,e);
}
void main() {
    highp vec2 p=gl_FragCoord.xy*pc.invOutput;
    highp vec2 o=pc.invSource*(pc.refine!=0u?4.0:12.0);
    float center=readY(p,true);
    vec4 ref=readPatch(p,o,true);
    float zero=cost(p,vec2(0),o,center,ref,2.0);
    highp vec2 bestD=vec2(0);
    float best=zero,second=2.0;
    float energy=dot(abs(ref-vec4(center)),vec4(0.25));
    // Flat unchanged areas are not reliable motion observations.
    if(zero<0.006 && energy<0.012) {
        outColor=vec4(vec2(BIAS),0.0,zero);return;
    }
    if(pc.refine!=0u) {
        highp vec4 coarse=textureLod(coarseField,p,0.0);
        highp vec2 seed=(coarse.rg-BIAS)*SCALE;
        candidate(p,seed,o,center,ref,bestD,best,second);
    }
    if(pc.useCamera!=0u) {
        highp vec2 seed=pc.cameraSeedPx*(pc.reverse!=0u?-1.0:1.0);
        // Both clip-Y signs are candidates, not authoritative motion.
        candidate(p,seed,o,center,ref,bestD,best,second);
        candidate(p,seed*vec2(1,-1),o,center,ref,bestD,best,second);
    }
    if(pc.refine==0u) {
        for(int level=0;level<3;++level) {
            highp float stepPx=level==0?48.0:(level==1?24.0:12.0);
            highp vec2 origin=bestD;
            for(int y=-1;y<=1;++y) for(int x=-1;x<=1;++x) {
                if(x==0&&y==0) continue;
                candidate(p,origin+vec2(x,y)*stepPx,o,center,ref,bestD,best,second);
            }
        }
    } else {
        for(int level=0;level<(pc.eco!=0u?3:4);++level) {
            highp float stepPx=level==0?8.0:(level==1?4.0:(level==2?2.0:0.75));
            highp vec2 origin=bestD;
            for(int y=-1;y<=1;++y) for(int x=-1;x<=1;++x) {
                if((x==0&&y==0)||(level>0&&x!=0&&y!=0)) continue;
                candidate(p,origin+vec2(x,y)*stepPx,o,center,ref,bestD,best,second);
            }
        }
    }
    float improvement=max(0.0,zero-best);
    float match=1.0-smoothstep(0.025,0.15,best);
    float distinct=smoothstep(0.002,0.025,max(0.0,second-best));
    float confidence=match*smoothstep(0.003,0.028,improvement)*
                     smoothstep(0.008,0.045,energy)*mix(0.35,1.0,distinct);
    outColor=vec4(bestD/SCALE+BIAS,confidence,clamp(zero,0.0,1.0));
}

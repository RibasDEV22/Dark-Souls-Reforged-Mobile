#version 450
precision mediump float;
layout(set=0,binding=0) uniform sampler2D spatialColor;
layout(set=0,binding=1) uniform sampler2D historyColor;
layout(set=0,binding=2) uniform highp sampler2D checkedFlow;
layout(set=0,binding=3) uniform highp sampler2D currentDepth;
layout(set=0,binding=4) uniform highp sampler2D previousDepth;
layout(push_constant) uniform Params {
    highp vec2 invOutput;
    highp vec2 invSource;
    highp float strength;
    uint linearColor;
} pc;
layout(location=0) out vec4 outColor;
const highp float BIAS=128.0/255.0;
const highp float SCALE=96.0*255.0/127.0;
highp float depthAt(highp sampler2D s,highp vec2 uv) {
    highp ivec2 size=textureSize(s,0);
    return texelFetch(s,clamp(ivec2(floor(uv*vec2(size))),ivec2(0),size-1),0).r;
}
bool validZ(highp float z){return !isnan(z)&&!isinf(z)&&z>=0.0&&z<=1.0;}
highp float gap(highp float a,highp float b){
    highp float x=max(1.0-a,0.0000005),y=max(1.0-b,0.0000005);
    return abs(x-y)/max(x,y);
}
highp float colorGap(vec3 a,vec3 b) {
    highp vec3 x=max(a,vec3(0)),y=max(b,vec3(0));
    if(pc.linearColor!=0u){x=sqrt(x);y=sqrt(y);}
    highp vec3 d=abs(x-y);
    return max(d.r,max(d.g,d.b));
}
void main(){
    highp vec2 uv=gl_FragCoord.xy*pc.invOutput;
    vec4 current=textureLod(spatialColor,uv,0.0);
    outColor=current;
    // Confidence belongs to a validated cell, not a bilinear mixture of
    // valid and rejected cells. Reject disagreement with interpolated motion.
    highp ivec2 flowSize=textureSize(checkedFlow,0);
    highp ivec2 cell=clamp(ivec2(floor(uv*vec2(flowSize))),ivec2(0),flowSize-1);
    highp vec4 verified=texelFetch(checkedFlow,cell,0);
    if(any(isnan(verified))||any(isinf(verified)))return;
    highp float confidence=smoothstep(0.08,0.55,verified.b)*(1.0-clamp(verified.a,0.0,1.0));
    if(confidence<=0.0)return;
    highp vec4 flow=textureLod(checkedFlow,uv,0.0);
    if(any(isnan(flow))||any(isinf(flow)))return;
    highp vec2 mv=(flow.rg-BIAS)*SCALE;
    highp float disagreement=length((flow.rg-verified.rg)*SCALE);
    confidence=min(confidence,smoothstep(0.08,0.55,flow.b)*(1.0-clamp(flow.a,0.0,1.0)));
    confidence*=1.0-smoothstep(0.8,2.5,disagreement);
    if(confidence<=0.0)return;
    highp vec2 prev=uv-mv*pc.invSource;
    highp vec2 margin=pc.invOutput*0.5;
    if(any(lessThan(prev,margin))||any(greaterThan(prev,1.0-margin)))return;
    highp float z=depthAt(currentDepth,uv),oldZ=depthAt(previousDepth,prev);
    if(!validZ(z)||!validZ(oldZ))return;
    highp float depthWeight=1.0-smoothstep(0.025,0.12,gap(z,oldZ));
    if(depthWeight<=0.0)return;
    // Reject coarse flow leaking across a silhouette: inspect the
    // current source cell's other depths only after the cheap gates.
    highp vec2 texel=pc.invSource;
    highp float zx=depthAt(currentDepth,uv+vec2(texel.x,0)),
                zy=depthAt(currentDepth,uv+vec2(0,texel.y)),
                zn=depthAt(currentDepth,uv-vec2(texel.x,0)),
                zw=depthAt(currentDepth,uv-vec2(0,texel.y));
    if(!validZ(zx)||!validZ(zy)||!validZ(zn)||!validZ(zw))return;
    highp float edge=max(max(gap(z,zx),gap(z,zy)),max(gap(z,zn),gap(z,zw)));
    depthWeight*=1.0-0.85*smoothstep(0.035,0.25,edge);
    vec3 history=textureLod(historyColor,prev,0.0).rgb;
    if(any(isnan(history))||any(isinf(history)))return;
    highp float photometric=1.0-smoothstep(0.035,0.16,colorGap(current.rgb,history));
    if(photometric<=0.0)return;
    // Cross-neighborhood envelope in output space; keeps recursive history
    // inside current local color range without extra persistent moments.
    vec3 n=textureLod(spatialColor,uv-vec2(0,pc.invOutput.y),0.0).rgb;
    vec3 s=textureLod(spatialColor,uv+vec2(0,pc.invOutput.y),0.0).rgb;
    vec3 w=textureLod(spatialColor,uv-vec2(pc.invOutput.x,0),0.0).rgb;
    vec3 e=textureLod(spatialColor,uv+vec2(pc.invOutput.x,0),0.0).rgb;
    vec3 lo=min(current.rgb,min(min(n,s),min(w,e)));
    vec3 hi=max(current.rgb,max(max(n,s),max(w,e)));
    // Variance-assisted envelope, restricted to observed current extrema.
    // No moment buffers or color-space conversion of the stored history.
    highp vec3 mean=(current.rgb+n+s+w+e)*0.2;
    highp vec3 v0=current.rgb-mean,v1=n-mean,v2=s-mean,v3=w-mean,v4=e-mean;
    highp vec3 sigma=sqrt(max((v0*v0+v1*v1+v2*v2+v3*v3+v4*v4)*0.2,vec3(0)));
    highp vec3 lower=max(lo,mean-1.25*sigma),upper=min(hi,mean+1.25*sigma);
    vec3 clipped=clamp(history,lower,upper);
    highp float clampWeight=1.0-smoothstep(0.008,0.07,colorGap(history,clipped));
    highp float motionWeight=1.0-0.6*smoothstep(4.0,32.0,length(mv));
    highp float weight=0.55*clamp(pc.strength,0.0,1.0)*confidence*depthWeight*photometric*clampWeight*motionWeight;
    // A low-displacement match is deliberately capped below moving
    // confidence, since no native velocity or jitter is available.
    if(length(mv)<=0.8)weight=min(weight,0.30);
    outColor=vec4(mix(current.rgb,clipped,weight),current.a);
}

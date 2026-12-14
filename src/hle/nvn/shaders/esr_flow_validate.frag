#version 450
precision mediump float;
layout(set=0,binding=0) uniform highp sampler2D forwardFlow;
layout(set=0,binding=1) uniform highp sampler2D reverseFlow;
layout(set=0,binding=2) uniform sampler2D lumaPair;
layout(push_constant) uniform Params {
    highp vec2 invFlow;
    highp vec2 invSource;
} pc;
layout(location=0) out vec4 outColor;
const highp float BIAS=128.0/255.0;
const highp float SCALE=96.0*255.0/127.0;
bool finite4(highp vec4 x){return !any(isnan(x))&&!any(isinf(x));}
bool inside(highp vec2 p){
    return all(greaterThanEqual(p,vec2(0)))&&all(lessThanEqual(p,vec2(1)));
}
highp float errorAt(highp vec2 p,highp vec2 prev,bool stationary){
    highp vec2 pair=textureLod(lumaPair,p,0.0).rg;
    if(stationary)return abs(pair.r-pair.g);
    return abs(pair.r-textureLod(lumaPair,prev,0.0).g);
}
highp float patchError(highp vec2 p,highp vec2 prev,bool stationary,highp float reject){
    highp vec2 o=pc.invSource*4.0;
    // Clamped samples outside the real image are not correspondence evidence.
    if(any(lessThan(p,o))||any(greaterThan(p,1.0-o))||
       any(lessThan(prev,o))||any(greaterThan(prev,1.0-o)))return 1.0;
    highp float a=errorAt(p,prev,stationary);
    if(a>=reject)return a;
    highp float b=errorAt(p+vec2(o.x,0),prev+vec2(o.x,0),stationary);
    highp float c=errorAt(p-vec2(o.x,0),prev-vec2(o.x,0),stationary);
    highp float d=errorAt(p+vec2(0,o.y),prev+vec2(0,o.y),stationary);
    highp float e=errorAt(p-vec2(0,o.y),prev-vec2(0,o.y),stationary);
    return max(a,0.4*a+0.15*(b+c+d+e));
}
void main(){
    highp vec2 uv=gl_FragCoord.xy*pc.invFlow;
    highp vec4 f=textureLod(forwardFlow,uv,0.0);
    outColor=vec4(vec2(BIAS),0.0,1.0);
    if(!finite4(f))return;
    highp vec2 mv=(f.rg-BIAS)*SCALE;
    highp vec2 prev=uv-mv*pc.invSource;
    if(!inside(prev))return;
    highp vec4 r=textureLod(reverseFlow,prev,0.0);
    if(!finite4(r))return;
    highp vec2 back=(r.rg-BIAS)*SCALE;
    highp float speed=length(mv),reverseSpeed=length(back);
    highp float conf=0.0,reactive=1.0;
    // A stationary match is independently verified from both real luma
    // planes; zero EFG confidence alone is NOT evidence of a static pixel.
    if(speed<=0.8&&reverseSpeed<=0.8){
        highp float e=patchError(uv,uv,true,0.035);
        reactive=smoothstep(0.006,0.035,e);
        conf=0.48*(1.0-reactive)*(1.0-smoothstep(0.004,0.025,max(f.a,r.a)));
        if(conf>0.0)outColor=vec4(vec2(BIAS),conf,reactive);
        return;
    }
    // Moving correspondence requires a reliable reverse estimate, not
    // the EFG interpolation path's permissive missing-reverse fallback.
    if(f.b<0.06||r.b<0.06)return;
    highp float residual=length(mv+back);
    highp float tolerance=1.0+0.08*speed;
    highp float agreement=1.0-smoothstep(tolerance,2.5*tolerance,residual);
    if(agreement<=0.0)return;
    highp float e=patchError(uv,prev,false,0.08);
    reactive=smoothstep(0.012,0.08,e);
    conf=sqrt(clamp(f.b*r.b,0.0,1.0))*agreement*(1.0-reactive);
    // B is correspondence confidence, A is photometric reactivity.
    outColor=vec4(f.rg,clamp(conf,0.0,1.0),reactive);
}

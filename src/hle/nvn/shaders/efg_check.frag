#version 450
precision mediump float;
layout(set=0,binding=0) uniform sampler2D forwardFlow;
layout(set=0,binding=1) uniform sampler2D reverseFlow;
layout(set=0,binding=2) uniform sampler2D currentDepth;
layout(push_constant) uniform Params { highp vec2 invFlow; highp vec2 invSource; uint reverse; uint depth; } pc;
layout(location=0) out vec4 outColor;
const highp float BIAS=128.0/255.0;
const highp float SCALE=96.0*255.0/127.0;
bool inside(highp vec2 p) {
    return all(greaterThanEqual(p,vec2(0)))&&all(lessThanEqual(p,vec2(1)));
}
void main() {
    highp vec2 uv=gl_FragCoord.xy*pc.invFlow;
    highp vec4 f=textureLod(forwardFlow,uv,0.0);
    highp vec2 d=(f.rg-BIAS)*SCALE;
    highp vec2 prev=uv-d*pc.invSource;
    float conf=f.b;
    if(!inside(prev)) conf=0.0;
    else if(pc.reverse!=0u && conf>0.015) {
        highp vec4 back=textureLod(reverseFlow,prev,0.0);
        highp vec2 rev=(back.rg-BIAS)*SCALE;
        highp float residual=length(d+rev);
        highp float tolerance=1.5+0.12*length(d);
        float agreement=1.0-smoothstep(tolerance,tolerance*3.0,residual);
        conf*=mix(0.38,agreement,smoothstep(0.015,0.25,back.b));
    }
    if(pc.depth!=0u && conf>0.015) {
        highp float z=textureLod(currentDepth,uv,0.0).r;
        highp vec2 off=d*pc.invSource*0.5;
        highp float za=textureLod(currentDepth,clamp(uv+off,vec2(0),vec2(1)),0.0).r;
        highp float zb=textureLod(currentDepth,clamp(uv-off,vec2(0),vec2(1)),0.0).r;
        highp float edge=max(abs(z-za),abs(z-zb));
        conf*=1.0-0.85*smoothstep(0.0015,0.018,edge);
    }
    outColor=vec4(f.rg,clamp(conf,0.0,1.0),f.a);
}

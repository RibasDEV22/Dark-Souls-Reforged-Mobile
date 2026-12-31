#version 450
precision mediump float;
layout(set=0,binding=0) uniform sampler2D lumaPair;
layout(set=0,binding=1) uniform sampler2D validatedFlow;
layout(push_constant) uniform Params { highp vec2 invSource; } pc;
layout(location=0) out vec4 outColor;
const highp float BIAS=128.0/255.0;
const highp float SCALE=96.0*255.0/127.0;
// One pixel per real pair. Sample an 8x8 stratified grid, compare raw
// and motion-compensated luminance, and distinguish exposure from cuts.
void main() {
    highp float a=0.0,b=0.0,aa=0.0,bb=0.0,ab=0.0;
    highp float raw=0.0,residual=0.0,support=0.0;
    for(int y=0;y<8;++y) for(int x=0;x<8;++x) {
        highp vec2 p=(vec2(x,y)+vec2(0.5))/8.0;
        highp vec2 l=textureLod(lumaPair,p,0.0).rg;
        highp vec4 f=textureLod(validatedFlow,p,0.0);
        highp vec2 q=p-(f.rg-BIAS)*SCALE*pc.invSource;
        highp float e=abs(l.r-l.g);
        highp float w=smoothstep(0.05,0.45,f.b);
        if(any(lessThan(q,vec2(0)))||any(greaterThan(q,vec2(1)))) w=0.0;
        highp float old=textureLod(lumaPair,clamp(q,vec2(0),vec2(1)),0.0).g;
        highp float warped=abs(l.r-old);
        a+=l.r;b+=l.g;aa+=l.r*l.r;bb+=l.g*l.g;ab+=l.r*l.g;
        raw+=e;residual+=mix(e,min(e,warped),w);
        support+=w;
    }
    a*=1.0/64.0;b*=1.0/64.0;aa*=1.0/64.0;bb*=1.0/64.0;ab*=1.0/64.0;
    raw*=1.0/64.0;residual*=1.0/64.0;support*=1.0/64.0;
    highp float va=max(aa-a*a,0.0),vb=max(bb-b*b,0.0);
    highp float corr=clamp((ab-a*b)*inversesqrt(max(va*vb,0.00000001)),-1.0,1.0);
    // Correlated exposure changes should not automatically be cuts.
    highp float cut=smoothstep(0.09,0.23,residual)*
        (1.0-smoothstep(0.10,0.65,corr))*(1.0-smoothstep(0.20,0.65,support));
    // Large black/white transitions have no meaningful correlation.
    highp float flatness=1.0-smoothstep(0.001,0.008,max(va,vb));
    cut=max(cut,flatness*smoothstep(0.20,0.50,abs(a-b)));
    outColor=vec4(clamp(cut,0.0,1.0),clamp(raw,0.0,1.0),
                  clamp(residual,0.0,1.0),clamp(support,0.0,1.0));
}

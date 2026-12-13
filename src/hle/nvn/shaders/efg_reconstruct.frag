#version 450
precision mediump float;
layout(set=0,binding=0) uniform sampler2D currentFrame;
layout(set=0,binding=1) uniform sampler2D previousFrame;
layout(set=0,binding=2) uniform sampler2D forwardFlow;
layout(set=0,binding=3) uniform sampler2D reverseFlow;
layout(set=0,binding=4) uniform sampler2D sceneInfo;
layout(push_constant) uniform Params {
    highp vec2 invSource;
    highp vec2 invFlow;
    highp float phase;
    uint hasReverse;
    uint eco;
} pc;
layout(location=0) out vec4 outColor;
const highp float BIAS=128.0/255.0;
const highp float SCALE=96.0*255.0/127.0;
bool inside(highp vec2 p) {
    return all(greaterThanEqual(p,vec2(0)))&&all(lessThanEqual(p,vec2(1)));
}
highp vec2 displacement(highp vec4 f) { return (f.rg-BIAS)*SCALE*pc.invSource; }
float colorError(vec3 a,vec3 b) {
    vec3 d=abs(a-b);
    return max(d.r,max(d.g,d.b));
}
float reliability(float c) { return smoothstep(0.035,0.42,c); }
// Invert the forward current-domain warp at target time by two fixed-point
// samples. Reverse flow is previous-domain, never interpreted as forward.
void main() {
    highp vec2 uv=gl_FragCoord.xy*pc.invSource;
    float t=clamp(pc.phase,0.0,1.0);
    vec4 cur=textureLod(currentFrame,uv,0.0);
    float cut=texelFetch(sceneInfo,ivec2(0),0).r;
    if(cut>=0.65 || t>=0.999) {outColor=cur;return;}
    vec4 old=textureLod(previousFrame,uv,0.0);
    if(t<=0.001) {outColor=old;return;}
    highp vec4 f=textureLod(forwardFlow,uv,0.0);
    float delta=colorError(cur.rgb,old.rgb);
    // Unchanged pixels need no expensive reconstruction.
    if(delta<0.008 && f.a<0.012 && f.b<0.07) {outColor=cur;return;}
    highp vec2 q=uv+(1.0-t)*displacement(f);
    highp vec4 fq=textureLod(forwardFlow,clamp(q,vec2(0),vec2(1)),0.0);
    highp vec2 next=uv+(1.0-t)*displacement(fq);
    highp vec2 prev=uv-t*displacement(fq);
    float wc=inside(next)?reliability(fq.b):0.0;
    float wp=inside(prev)?wc:0.0;
    if(pc.hasReverse!=0u) {
        highp vec4 r=textureLod(reverseFlow,uv,0.0);
        highp vec2 p=uv+t*displacement(r);
        highp vec4 rp=textureLod(reverseFlow,clamp(p,vec2(0),vec2(1)),0.0);
        prev=uv+t*displacement(rp);
        wp=inside(prev)?reliability(rp.b):0.0;
        // Reverse confidence is raw; validate it against the current-domain
        // forward field at the point that the previous-domain vector maps to.
        highp vec2 end=prev-displacement(rp);
        if(!inside(end)) wp=0.0;
        else if(wp>0.01) {
            highp vec4 fr=textureLod(forwardFlow,end,0.0);
            highp vec2 dp=(displacement(fr)+displacement(rp))/pc.invSource;
            highp float error=length(dp);
            highp float tol=2.0+0.13*length(displacement(rp)/pc.invSource);
            wp*=mix(0.25,1.0-smoothstep(tol,3.0*tol,error),reliability(fr.b));
        }
    }
    vec3 c=wc>0.0?textureLod(currentFrame,next,0.0).rgb:cur.rgb;
    vec3 p=wp>0.0?textureLod(previousFrame,prev,0.0).rgb:old.rgb;
    float mismatch=colorError(c,p);
    float same=1.0-smoothstep(0.045,0.23,mismatch);
    // Preserve a stationary real sample in poorly supported regions instead
    // of blending unrelated geometry. One-sided evidence can fill a hole,
    // but only near the corresponding unwarped endpoint color.
    vec3 stable=delta<0.025?mix(old.rgb,cur.rgb,t):(t<0.5?old.rgb:cur.rgb);
    float cNear=1.0-smoothstep(0.10,0.35,colorError(c,cur.rgb));
    float pNear=1.0-smoothstep(0.10,0.35,colorError(p,old.rgb));
    float oneC=wc*cNear*(1.0-wp*0.65);
    float oneP=wp*pNear*(1.0-wc*0.65);
    float sum=wc*t+wp*(1.0-t);
    vec3 both=(c*(wc*t)+p*(wp*(1.0-t)))/max(sum,0.0001);
    float bothTrust=min(wc,wp)*same;
    vec3 one=oneC>=oneP?c:p;
    float oneTrust=max(oneC,oneP)*0.70;
    // Selective neighborhood repair: use one photometrically checked
    // neighboring vector only when both primary paths have poor support.
    if(pc.eco==0u && max(wc,wp)<0.30 && delta>0.025) {
        highp vec4 best=f;
        for(int i=0;i<4;++i) {
            highp vec2 off=i==0?vec2(pc.invFlow.x,0):i==1?vec2(-pc.invFlow.x,0):
                           i==2?vec2(0,pc.invFlow.y):vec2(0,-pc.invFlow.y);
            highp vec4 n=textureLod(forwardFlow,clamp(uv+off,vec2(0),vec2(1)),0.0);
            if(n.b>best.b) best=n;
        }
        if(best.b>0.30) {
            highp vec2 d=displacement(best);
            highp vec2 np=uv-t*d,nc=uv+(1.0-t)*d;
            if(inside(np)&&inside(nc)) {
                vec3 ca=textureLod(currentFrame,nc,0.0).rgb;
                vec3 pa=textureLod(previousFrame,np,0.0).rgb;
                float agreement=1.0-smoothstep(0.025,0.12,colorError(ca,pa));
                float edgeGuard=1.0-smoothstep(0.06,0.25,colorError(ca,cur.rgb));
                float repair=0.55*reliability(best.b)*agreement*edgeGuard;
                if(repair>bothTrust && repair>oneTrust) {
                    both=mix(pa,ca,t);bothTrust=repair;
                }
            }
        }
    }
    vec3 resolved=mix(stable,one,oneTrust*(1.0-bothTrust));
    resolved=mix(resolved,both,bothTrust);
    // Gradual cut protection for borderline cases; high cut exits above.
    resolved=mix(resolved,cur.rgb,smoothstep(0.25,0.65,cut));
    outColor=vec4(resolved,cur.a);
}

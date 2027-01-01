#version 450
#extension GL_GOOGLE_include_directive : require
precision mediump float;
layout(set=0,binding=0) uniform sampler2D scene;
layout(set=0,binding=1) uniform highp sampler2D depthImage;
layout(push_constant) uniform Params { uint effects; highp float invW; highp float invH; highp float srcW; highp float srcH; highp float focusQ;
    uint nativeValid; highp float clipNear; highp float clipFar; highp float farBegin; highp float farEnd;
    highp float farStrength; highp float nearBegin; highp float nearEnd; highp float nearStrength;
    highp float aoRadius; highp float aoBias; highp float aoPower; highp float aoIntensity; } pc;
layout(location=0) out vec4 outColor;
#include "enhanced_depth_common.glsl"
// The backend guarantees depth and scene extents match, with ceil(size/2)
 // for the reduced target. Choose an exact representative texel on that grid.
highp ivec2 representative(highp ivec2 p, highp ivec2 size) {
    return p*2 + ivec2(1) - (size & ivec2(1));
}
highp float depthPixel(highp ivec2 p) {
    highp float z=texelFetch(depthImage,p,0).r;
    return (isnan(z)||isinf(z))?1.0:clamp(z,0.0,1.0);
}
// Evaluate symmetric integer pairs independently before interpolating their
// responses. Interpolating depths across silhouettes would create false AO.
highp float contactPair(highp ivec2 center, highp ivec2 size, highp ivec2 d,
                        highp float q, highp float invQ, highp float bias) {
    highp ivec2 lo=min(center-d,center+d), hi=max(center-d,center+d);
    if(any(lessThan(lo,ivec2(0)))||any(greaterThanEqual(hi,size))) return 0.0;
    highp float za=depthPixel(center+d),zb=depthPixel(center-d);
    if(sky(za)||sky(zb)) return 0.0;
    highp float a=(invDistance(za)-q)*invQ;
    highp float b=(invDistance(zb)-q)*invQ;
    highp float curve=max(a+b,0.0);
    highp float front=max(max(a,b),0.0);
    highp float back=max(-min(a,b),0.0);
    highp float sameSurface=1.0-smoothstep(0.035,0.15,max(front,back));
    highp float deadZone=max(0.0020*bias,0.00000036*invQ);
    return smoothstep(deadZone,deadZone+0.027*bias,curve)*
           smoothstep(0.002*bias,0.032*bias,front)*sameSurface;
}
float contactAO(highp ivec2 center, highp ivec2 size, highp float z) {
    if(sky(z)||pc.aoIntensity<=0.0) return 1.0;
    bool nativeAO=(pc.nativeValid&1u)!=0u;
    if(nativeAO&&(pc.aoRadius<=0.0||pc.aoPower<=0.0)) return 1.0;
    highp float q=invDistance(z);
    highp float fade=aoDistanceWeight(q)*(1.0-smoothstep(0.14,0.60,q));
    if(fade<0.001) return 1.0;
    highp float radiusScale=nativeAO?clamp(pc.aoRadius/0.56,0.15,2.0):1.0;
    highp float radius=clamp(5.0*radiusScale*sqrt(q/0.018),2.0,12.0);
    const ivec2 dirs[4]=ivec2[](ivec2(1,0),ivec2(0,1),ivec2(1,1),ivec2(-1,1));
    highp float bias=nativeAO?clamp(pc.aoBias/0.30,0.3,2.0):1.0;
    highp float occ=0.0;
    highp float invQ=1.0/q;
    for(int i=0;i<4;i++) {
        highp float r=max(1.0,radius*(i<2?0.65:0.4596194));
        int lower=int(floor(r));
        highp float blend=fract(r);
        highp float a=contactPair(center,size,dirs[i]*lower,q,invQ,bias);
        highp float b=contactPair(center,size,dirs[i]*(lower+1),q,invQ,bias);
        occ+=mix(a,b,blend);
    }
    highp float power=nativeAO?clamp(pc.aoPower/0.31,0.0,2.0):1.0;
    return 1.0-fade*0.32*(1.0-exp(-occ*0.68*power));
}
float aoLighting(float visibility) {
    return 1.0-clamp((1.0-clamp(visibility,0.68,1.0))*pc.aoIntensity,0.0,0.55);
}
void main() {
    highp vec2 uv=gl_FragCoord.xy*vec2(pc.invW,pc.invH);
    highp vec2 t=vec2(pc.srcW,pc.srcH);
    highp ivec2 size=textureSize(depthImage,0);
    highp ivec2 center=representative(ivec2(gl_FragCoord.xy),size);
    highp float z=depthPixel(center);
    float ao=(pc.effects&1u)!=0u?contactAO(center,size,z):1.0;
    vec3 blur=vec3(0.0);
    // AO-only path does not sample scene color at all.
    if((pc.effects&2u)!=0u) {
        highp float proximity=dofProximity();
        uv=(vec2(center)+0.5)/vec2(size);
        vec3 centerColor=textureLod(scene,uv,0.0).rgb*aoLighting(ao);
        float signedC=signedCircleOfConfusion(z,proximity);
        float c=abs(signedC);
        blur=centerColor;
        if(c>0.025) {
            // Keep the proven near-field radius response, but give fixed
            // far-background defocus a substantially wider disk. This changes
            // sample footprint only; the existing 24-tap budget is unchanged.
            highp float radiusScale=signedC>0.0?16.0:mix(7.0,13.0,proximity);
            highp vec2 r=t*(1.0+radiusScale*c);
            vec3 sum=centerColor*0.65;
            float total=0.65;
            // Fixed golden-angle disk: no sparse rings or directional spokes.
            const int count=24;
            const vec2 disk[24]=vec2[](vec2(0.14433757,0.00000000),vec2(-0.18434222,0.16887257),vec2(0.02821653,-0.32151282),vec2(0.23235143,0.30306129),vec2(-0.42639345,-0.07542300),vec2(0.40391710,-0.25693899),vec2(-0.13510236,0.50257406),vec2(-0.25765486,-0.49609875),vec2(0.55900798,0.20414882),vec2(-0.58155466,0.24005731),vec2(0.28034778,-0.59908691),vec2(0.20716987,0.66049020),vec2(-0.62441240,-0.36185975),vec2(0.73250683,-0.16103957),vec2(-0.44703752,0.63586486),vec2(-0.10327601,-0.79697390),vec2(0.63401345,0.53434721),vec2(-0.85318337,0.03528181),vec2(0.62233178,-0.61930323),vec2(-0.04163641,0.90042568),vec2(-0.59215068,-0.70959442),vec2(0.93803206,0.12621089),vec2(-0.79479267,0.55299603),vec2(0.21718308,-0.96540053));
            const float diskWeight[24]=float[](0.95918946,0.88249690,0.81193635,0.74701750,0.68728928,0.63233666,0.58177781,0.53526143,0.49246429,0.45308902,0.41686202,0.38353157,0.35286608,0.32465247,0.29869469,0.27481238,0.25283960,0.23262366,0.21402410,0.19691168,0.18116749,0.16668213,0.15335497,0.14109338);
            highp float centerQ=invDistance(z);
            float centerSign=sign(signedC);
            for(int i=0;i<count;i++) {
                highp vec2 p=uv+disk[i]*r;
                if(any(lessThan(p,0.5*t))||any(greaterThan(p,vec2(1.0)-0.5*t))) continue;
                highp float other=depthAt(p);
                float neighborSigned=signedCircleOfConfusion(other,proximity);
                float neighborC=abs(neighborSigned);
                float ringWeight=diskWeight[i];
                float weight=ringWeight*
                    (1.0-smoothstep(0.035,0.23,max(c-neighborC,0.0)));
                weight*=1.0-smoothstep(0.025,0.22,max(-centerSign*neighborSigned,0.0));
                weight*=dofSampleWeight(centerQ,invDistance(other),signedC);
                weight*=1.0-smoothstep(0.25,0.80,depthDifference(z,other));
                if(weight>0.005) {
                    // Apply local AO before optical integration (depth-compatible approximation).
                    // Reuse center visibility for depth-compatible optical taps.
                    // Avoid nesting the 16-fetch AO kernel inside the DOF gather.
                    float lighting=aoLighting(ao);
                    sum+=textureLod(scene,p,0.0).rgb*(weight*lighting);
                    total+=weight;
                }
            }
            blur=sum/total;
        }
    }
    outColor=vec4(blur,ao);
}

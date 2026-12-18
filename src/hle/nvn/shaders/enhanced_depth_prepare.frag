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
float contactAO(highp ivec2 center, highp ivec2 size, highp float z) {
    if(sky(z)||pc.aoIntensity<=0.0) return 1.0;
    bool nativeAO=(pc.nativeValid&1u)!=0u;
    if(nativeAO&&(pc.aoRadius<=0.0||pc.aoPower<=0.0)) return 1.0;
    highp float q=invDistance(z);
    // Close to the near plane, screen-space depth is an unreliable proxy for
    // contact shading. Fade smoothly rather than darkening the whole wall.
    highp float fade=aoDistanceWeight(q)*(1.0-smoothstep(0.18,0.65,q));
    if(fade<0.001) return 1.0;
    highp float radiusScale=nativeAO?clamp(pc.aoRadius/0.56,0.15,2.0):1.0;
    highp float radius=clamp(5.0*radiusScale*sqrt(q/0.018),2.0,12.0);
    int inner=max(1,int(floor(radius*0.45+0.5)));
    int outer=max(1,int(floor(radius*0.7071068+0.5)));
    const ivec2 dirs[4]=ivec2[](ivec2(1,0),ivec2(0,1),ivec2(1,1),ivec2(-1,1));
    highp float bias=nativeAO?clamp(pc.aoBias/0.30,0.3,2.0):1.0;
    highp float occ=0.0;
    highp float invQ=1.0/q;
    for(int i=0;i<4;i++) {
        // Opposite offsets MUST be exact integers around the sampled center.
        // Fractional UV + floor() made the two taps asymmetric on sloped
        // planes, creating false curvature and periodic vertical stripes.
        highp ivec2 d=dirs[i]*(i<2?inner:outer);
        highp ivec2 lo=min(center-d,center+d), hi=max(center-d,center+d);
        if(any(lessThan(lo,ivec2(0)))||any(greaterThanEqual(hi,size))) continue;
        highp float za=depthPixel(center+d),zb=depthPixel(center-d);
        if(sky(za)||sky(zb)) continue;
        highp float a=(invDistance(za)-q)*invQ;
        highp float b=(invDistance(zb)-q)*invQ;
        highp float curve=max(a+b,0.0);
        highp float front=max(max(a,b),0.0);
        highp float back=max(-min(a,b),0.0);
        highp float sameSurface=1.0-smoothstep(0.045,0.18,max(front,back));
        // Account for depth quantization and a steep but planar slope.
        highp float deadZone=max(0.0015*bias,0.00000024*invQ);
        highp float contact=smoothstep(deadZone,deadZone+0.0185*bias,curve)*
                           smoothstep(0.001*bias,0.025*bias,front);
        occ+=contact*sameSurface;
    }
    highp float power=nativeAO?clamp(pc.aoPower/0.31,0.0,2.0):1.0;
    return 1.0-fade*0.42*(1.0-exp(-occ*0.85*power));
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
        vec3 center=textureLod(scene,uv,0.0).rgb;
        float signedC=signedCircleOfConfusion(z,proximity);
        float c=abs(signedC);
        blur=center;
        if(c>0.025) {
            // Weighted disk: inner samples fill the gaps between outer taps.
            highp vec2 r=t*(1.0+mix(13.0,29.0,proximity)*c);
            vec3 sum=center*0.65;
            float total=0.65;
            const vec2 disk[20]=vec2[](
                vec2(0.30,0.30),vec2(-0.30,0.30),vec2(-0.30,-0.30),vec2(0.30,-0.30),
                vec2(0.83,0.0),vec2(0.0,0.83),vec2(-0.83,0.0),vec2(0.0,-0.83),
                vec2(0.59,0.59),vec2(-0.59,0.59),vec2(-0.59,-0.59),vec2(0.59,-0.59),
                vec2(0.50,0.0),vec2(-0.50,0.0),vec2(0.0,0.50),vec2(0.0,-0.50),
                vec2(0.92,0.38),vec2(-0.92,-0.38),vec2(-0.38,0.92),vec2(0.38,-0.92));
            int count=proximity>0.05?20:12;
            highp float centerQ=invDistance(z);
            float centerSign=sign(signedC);
            for(int i=0;i<count;i++) {
                highp vec2 p=uv+disk[i]*r;
                highp float other=depthAt(p);
                float neighborSigned=signedCircleOfConfusion(other,proximity);
                float neighborC=abs(neighborSigned);
                float ringWeight=i<4?1.0:(i<12?0.58:0.55*smoothstep(0.05,0.5,proximity));
                if(i>=4) ringWeight*=smoothstep(0.10,0.35,c);
                float weight=ringWeight*
                    (1.0-smoothstep(0.035,0.23,max(c-neighborC,0.0)));
                weight*=1.0-smoothstep(0.025,0.22,max(-centerSign*neighborSigned,0.0));
                weight*=dofSampleWeight(centerQ,invDistance(other),signedC);
                if(weight>0.005) {
                    sum+=textureLod(scene,p,0.0).rgb*weight;
                    total+=weight;
                }
            }
            blur=sum/total;
        }
    }
    outColor=vec4(blur,ao);
}

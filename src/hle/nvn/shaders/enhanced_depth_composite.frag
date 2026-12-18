#version 450
#extension GL_GOOGLE_include_directive : require
precision mediump float;
layout(set=0,binding=0) uniform sampler2D scene;
layout(set=0,binding=1) uniform sampler2D reduced;
layout(set=0,binding=2) uniform highp sampler2D depthImage;
layout(push_constant) uniform Params { uint effects; highp float invW; highp float invH; highp float halfW; highp float halfH; highp float focusQ;
    uint nativeValid; highp float clipNear; highp float clipFar; highp float farBegin; highp float farEnd;
    highp float farStrength; highp float nearBegin; highp float nearEnd; highp float nearStrength;
    highp float aoRadius; highp float aoBias; highp float aoPower; highp float aoIntensity; } pc;
layout(location=0) out vec4 outColor;
#include "enhanced_depth_common.glsl"
vec4 reconstruct(highp float z, vec3 original, float centerCoC, bool ao, highp float proximity) {
    // Four half-resolution texel centers. Weight by both bilinear footprint
    // and relative depth; the nearest color alone can be on the wrong surface.
    highp ivec2 size=textureSize(depthImage,0);
    highp ivec2 halfSize=textureSize(reduced,0);
    highp ivec2 phase=ivec2(1)-(size & ivec2(1));
    // Match the prepare pass's exact depth representative, including odd
    // resolutions. Interpolate between those positions, not UV guesses.
    highp vec2 f=(vec2(ivec2(gl_FragCoord.xy))-vec2(phase))*0.5;
    highp ivec2 base=ivec2(floor(f));
    highp vec2 frac=fract(f);
    vec3 blurSum=vec3(0.0);
    highp float aoSum=0.0, aoWeight=0.0;
    float blurWeight=0.0;
    bool blur=abs(centerCoC)>=0.025;
    highp float centerQ=invDistance(z);
    for(int i=0;i<4;i++) {
        highp ivec2 d=ivec2(i&1,i>>1);
        highp vec2 b=mix(1.0-frac,frac,vec2(d));
        highp float footprint=b.x*b.y;
        // At exact representatives, skip the three zero-weight taps.
        if(footprint<=0.0) continue;
        highp ivec2 p=clamp(base+d,ivec2(0),halfSize-1);
        highp float other=texelFetch(depthImage,p*2+phase,0).r;
        other=(isnan(other)||isinf(other))?1.0:clamp(other,0.0,1.0);
        highp float aw=ao&&!sky(other)?footprint*(1.0-smoothstep(0.018,0.12,depthDifference(z,other))):0.0;
        float bw=0.0;
        if(blur) {
            bw=footprint*(1.0-smoothstep(0.055,0.28,abs(centerCoC-signedCircleOfConfusion(other,proximity))));
            bw*=dofSampleWeight(centerQ,invDistance(other),centerCoC);
        }
        if(max(aw,bw)>0.001) {
            vec4 sampleValue=texelFetch(reduced,p,0);
            blurSum+=sampleValue.rgb*bw; blurWeight+=bw;
            aoSum+=sampleValue.a*aw; aoWeight+=aw;
        }
    }
    // The four bilinear neighbors already cover the receiving surface. An
    // extra axial skirt made AO bleed around silhouettes and added four
    // full-resolution depth reads per pixel. With no matching sample, use
    // the original color and full visibility.
    float visibility=mix(1.0,aoSum/max(aoWeight,0.0001),smoothstep(0.02,0.25,aoWeight));
    float lighting=ao?1.0-clamp((1.0-clamp(visibility,0.68,1.0))*pc.aoIntensity,0.0,0.55):1.0;
    return vec4(mix(original*lighting,blurSum/max(blurWeight,0.0001),smoothstep(0.02,0.25,blurWeight)),visibility);
}
void main() {
    highp vec2 uv=gl_FragCoord.xy*vec2(pc.invW,pc.invH);
    vec4 raw=textureLod(scene,uv,0.0);
    highp float z=texelFetch(depthImage,ivec2(gl_FragCoord.xy),0).r;
    z=(isnan(z)||isinf(z))?1.0:clamp(z,0.0,1.0);
    highp float proximity=(pc.effects&2u)!=0u?dofProximity():0.0;
    float centerCoC=(pc.effects&2u)!=0u?signedCircleOfConfusion(z,proximity):0.0;
    float c=abs(centerCoC);
    bool ao=(pc.effects&1u)!=0u&&pc.aoIntensity>0.0&&!sky(z)&&aoDistanceWeight(invDistance(z))>0.001;
    if(!ao&&c<0.025) {outColor=raw;return;}
    vec4 data=reconstruct(z,raw.rgb,centerCoC,ao,proximity);
    vec3 color=raw.rgb;
    if(ao) {
        float visibility = (isnan(data.a) || isinf(data.a)) ? 1.0 : clamp(data.a,0.68,1.0);
        color*=1.0-clamp((1.0-visibility)*pc.aoIntensity,0.0,0.55);
    }
    // Blend the shaded sharp scene with the already shaded optical gather.
    if(c>=0.025) color=mix(color,data.rgb,smoothstep(0.025,0.90,c));
    outColor=vec4(color,raw.a);
}

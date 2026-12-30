#version 450
#ifdef ESR_SPATIAL
#extension GL_GOOGLE_include_directive : require
#endif
#ifdef ESR_FULL_PRECISION
precision highp float;
precision highp sampler2D;
#else
precision mediump float;
#endif
layout(set=0,binding=0) uniform sampler2D scene;
layout(set=0,binding=1) uniform sampler2D bloomImage;
layout(set=0,binding=2) uniform sampler2D exposureImage;
#ifdef ESR_SPATIAL
layout(set=0,binding=3) uniform highp sampler2D esrDepth;
#endif
layout(push_constant) uniform Params {
    uint effects;
    uint linearColor;
    highp vec2 invOutput;
    highp vec2 invSource;
    uint aaMode; float vividScale; float nativeGlow;
    uint motionQuality; highp vec2 motionUv;
    uint preserveShadowLuma;
#ifdef ESR_SPATIAL
    uint esrQuality; highp float esrSharpness; uint esrUseDepth; uint esrLegacyGrade; highp float esrAA; highp float esrDepthStrength;
#endif
} pc;
layout(location=0) out vec4 outColor;

const vec3 LUMA = vec3(0.2126, 0.7152, 0.0722);
#ifdef ESR_SPATIAL
// 0 keeps the runtime quality path for adaptive changes without compiling a new pipeline.
layout(constant_id=0) const uint esrFixedQuality=0u;
#include "esr_spatial.glsl"
#endif
float aaLuma(vec3 c) {
    float y=dot(max(c,vec3(0.0)),LUMA);
    return pc.linearColor!=0u?sqrt(y):y;
}
float aaAt(highp vec2 p) { return aaLuma(textureLod(scene,p,0.0).rgb); }
// Directional filter: integrate along the inferred edge tangent; reject
// colors whose luminance falls outside the center neighborhood.
vec3 directionalAA(highp vec2 uv, vec3 center, highp vec2 t, float n,float s,float w,float e,
                   float lo,float hi,float m,uint quality) {
    highp vec2 gradient=vec2(e-w,s-n);
    highp float lengthMax=max(abs(gradient.x),abs(gradient.y));
    if(lengthMax<0.0001) return center;
    highp vec2 d=vec2(-gradient.y,gradient.x)*t/lengthMax;
    vec3 a=textureLod(scene,uv-d*0.45,0.0).rgb;
    vec3 b=textureLod(scene,uv+d*0.45,0.0).rgb;
    vec3 result=(a+b)*0.5;
    if(quality>=2u) {
        vec3 farPair=(textureLod(scene,uv-d*0.90,0.0).rgb+
                      textureLod(scene,uv+d*0.90,0.0).rgb)*0.5;
        float y=aaLuma(farPair);
        if(y>=lo&&y<=hi) result=mix(result,farPair,0.30);
    }
    if(quality>=3u) {
        vec3 outer=(textureLod(scene,uv-d*1.35,0.0).rgb+
                    textureLod(scene,uv+d*1.35,0.0).rgb)*0.5;
        float y=aaLuma(outer);
        if(y>=lo&&y<=hi) result=mix(result,outer,0.18);
    }
    float y=aaLuma(result);
    if(y<lo||y>hi) return center;
    return mix(center,result,quality==1u?0.70:0.85);
}
vec3 edgeAA(highp vec2 uv, vec3 center) {
    uint mode=clamp(pc.aaMode,1u,9u);
    uint family=(mode-1u)/3u, quality=(mode-1u)%3u+1u;
    highp vec2 t=pc.invSource;
    float m=aaLuma(center);
    float n=aaAt(uv-vec2(0.0,t.y)),s=aaAt(uv+vec2(0.0,t.y));
    float w=aaAt(uv-vec2(t.x,0.0)),e=aaAt(uv+vec2(t.x,0.0));
    float lo=min(m,min(min(n,s),min(w,e))),hi=max(m,max(max(n,s),max(w,e)));
    float contrast=hi-lo;
    float threshold=quality==1u?max(0.032,hi*0.075):quality==2u?max(0.022,hi*0.058):max(0.014,hi*0.042);
    if(contrast<threshold) return center;
    if(family==1u) return directionalAA(uv,center,t,n,s,w,e,lo,hi,m,quality);
    float h=abs(n+s-2.0*m),v=abs(w+e-2.0*m);
    float local=(n+s+w+e)*0.25;
    if(quality>=2u) {
        float nw=aaAt(uv-t),ne=aaAt(uv+vec2(t.x,-t.y));
        float sw=aaAt(uv+vec2(-t.x,t.y)),se=aaAt(uv+t);
        h=h*2.0+abs(nw+sw-2.0*w)+abs(ne+se-2.0*e);
        v=v*2.0+abs(nw+ne-2.0*n)+abs(sw+se-2.0*s);
        local=(2.0*(n+s+w+e)+nw+ne+sw+se)/12.0;
    }
    bool horizontal=h>=v;
    float a=horizontal?n:w,b=horizontal?s:e;
    bool negative=abs(a-m)>=abs(b-m);
    float other=negative?a:b;
    highp vec2 normal=horizontal?vec2(0.0,t.y):vec2(t.x,0.0);
    if(negative) normal=-normal;
    highp vec2 tangent=horizontal?vec2(t.x,0.0):vec2(0.0,t.y);
    float mid=(m+other)*0.5,edgeThreshold=max(abs(other-m)*0.25,0.0001);
    highp vec2 base=uv+normal*0.5;
    float dn=1.0,dp=1.0;
    float en=aaAt(base-tangent)-mid,ep=aaAt(base+tangent)-mid;
    int steps=quality==1u?2:quality==2u?5:8;
    for(int i=0;i<steps;i++) {
        bool left=abs(en)<edgeThreshold,right=abs(ep)<edgeThreshold;
        if(!left&&!right) break;
        float stepSize=i<2?1.0:2.0;
        if(left){dn+=stepSize;en=aaAt(base-tangent*dn)-mid;}
        if(right){dp+=stepSize;ep=aaAt(base+tangent*dp)-mid;}
    }
    bool nearLeft=dn<dp;
    float endpoint=nearLeft?en:ep;
    bool good=abs(endpoint)>=edgeThreshold&&((endpoint<0.0)!=(m<mid));
    float offset=good?max(0.0,0.5-min(dn,dp)/(dn+dp)):0.0;
    // Hybrid keeps the edge-search result independent from its subpixel correction.
    // A correction is allowed only when both the selected edge and local contrast agree.
    // This prevents isolated bright/dark texels from creating an arbitrary half-pixel shift.
    float hybridConfidence=0.0;
    if(family==2u && good) {
        float localCoverage=clamp(abs(local-m)/max(contrast,0.0001),0.0,1.0);
        float edgeCoherence=clamp(abs(a-b)/max(contrast,0.0001),0.0,1.0);
        hybridConfidence=smoothstep(0.08,0.62,localCoverage)*
                         smoothstep(0.12,0.72,edgeCoherence);
        float amount=quality==1u?0.18:quality==2u?0.25:0.32;
        offset=clamp(offset+hybridConfidence*amount*0.22,0.0,0.5);
    }
    if(offset<=0.001) return center;
    vec3 filtered=textureLod(scene,uv+normal*offset,0.0).rgb;
    if(family==2u) {
        // Blend rather than replacing the source pixel: retain fine texture and avoid
        // the over-smoothed look of a full directional resolve on short edges.
        float blend=quality==1u?0.68:quality==2u?0.78:0.86;
        blend*=mix(0.82,1.0,hybridConfidence);
        return mix(center,filtered,blend);
    }
    return filtered;
}
// Symmetric, center-weighted shutter kernel; no history buffer or temporal feedback.
// The CPU supplies a bounded half-length in source UV. Uniform branch across the pass.
vec3 motionPair(highp vec2 uv, highp vec2 d) {
    return textureLod(scene, uv - d, 0.0).rgb + textureLod(scene, uv + d, 0.0).rgb;
}
vec3 cameraMotionBlur(highp vec2 uv, vec3 center) {
    highp vec2 d = pc.motionUv;
    vec3 filtered;
    if (pc.motionQuality == 1u) {
        filtered = center * 0.50 + motionPair(uv, d * 0.72) * 0.25;
    } else if (pc.motionQuality == 2u) {
        filtered = center * 0.32 + motionPair(uv, d * 0.36) * 0.22
                                + motionPair(uv, d * 0.86) * 0.12;
    } else {
        filtered = center * 0.26 + motionPair(uv, d * 0.28) * 0.19
                                + motionPair(uv, d * 0.62) * 0.12
                                + motionPair(uv, d) * 0.06;
    }
    return filtered;
}
void main() {
    highp vec2 uv = gl_FragCoord.xy * pc.invOutput;
    vec4 raw = textureLod(scene, uv, 0.0);
    vec3 c = raw.rgb;

    // Temporary developer proof. Exactly one texture sample.
    if ((pc.effects & 16u) != 0u) {
        c = clamp(c, 0.0, 1.0);
        if (pc.linearColor != 0u) c = sqrt(c);
        c = vec3(0.30 + c.r * 0.65, c.g * 0.14, 0.32 + c.b * 0.64);
        if (pc.linearColor != 0u) c *= c;
        outColor = vec4(c, raw.a);
        return;
    }

    #ifdef ESR_SPATIAL
    c=esrSpatial(uv,raw.rgb);
    // ESR's diagonal coverage is used when FXAA-family AA is Off. When a
    // concrete edge/directional/hybrid mode is selected, use that filter
    // instead of stacking two spatial AA passes.
    if(pc.aaMode!=0u)c=edgeAA(uv,c);
    if(pc.effects==0u) {outColor=vec4(esrLegacyGrade(c),raw.a);return;}
    #else
    if (pc.aaMode != 0u) c = edgeAA(uv, c);
    if(pc.effects==0u) { outColor=vec4(c,raw.a); return; }
    #endif

    // Three bilinear taps around the center (120-degree distribution).
    // Detail and glow share them; no per-neighbor gamma conversion or textureSize.
    // Use source texels rather than output texels, including when scaling.
    if ((pc.effects & 6u) != 0u) {
        highp vec2 t = pc.invSource;
        vec3 a = textureLod(scene, uv + t * vec2(0.0, -1.20), 0.0).rgb;
        vec3 b = textureLod(scene, uv + t * vec2(1.03923, 0.60), 0.0).rgb;
        vec3 d = textureLod(scene, uv + t * vec2(-1.03923, 0.60), 0.0).rgb;
        vec3 avg = (a + b + d) * 0.33333334;
        float y = dot(c, LUMA);
        float mean = dot(avg, LUMA);
        if ((pc.effects & 4u) != 0u) {
            float ya = dot(a, LUMA), yb = dot(b, LUMA), yd = dot(d, LUMA);
            float lo = min(y, min(ya, min(yb, yd)));
            float hi = max(y, max(ya, max(yb, yd)));
            // Enhanced Clarity: gently compensates for low-resolution enlargement.
            // The scale ratio is supplied by the existing source/output reciprocals;
            // no new texture, pass, history or descriptor is required.
            float scaleRatio=max(pc.invSource.x/max(pc.invOutput.x,0.000001),
                                 pc.invSource.y/max(pc.invOutput.y,0.000001));
            float scaleBoost=smoothstep(1.0,4.0,scaleRatio);
            // Contrast-adaptive unsharp mask: recover low-amplitude texture
            // progressively as the source gets smaller, but stand down at
            // strong edges where an enlarged halo would be most visible.
            float localRange=hi-lo;
            float edgeConfidence=1.0-smoothstep(0.10,0.30,localRange);
            float signal=y-mean;
            float signalConfidence=smoothstep(0.0015,0.008,abs(signal));
            float gain=mix(0.22,0.58,scaleBoost)*(pc.aaMode!=0u?0.84:1.0)*
                       edgeConfidence*signalConfidence;
            float threshold=mix(0.0025,0.0045,scaleBoost);
            float recovered=sign(signal)*max(abs(signal)-threshold,0.0)*gain;
            float detailLimit=mix(0.014,0.045,scaleBoost);
            // Stay inside the measured local luminance envelope: no new
            // extrema, colored ringing, or synthetic edge overshoot.
            float detail=clamp(recovered,-detailLimit,detailLimit);
            detail=clamp(detail,lo-y,hi-y);
            c+=vec3(detail);
        }
        if ((pc.effects & 2u) != 0u) {
            // Local highlight diffusion, not an expensive wide-radius bloom.
            float knee = pc.linearColor != 0u ? 0.38 : 0.62;
            float bright = clamp((mean - knee) * (pc.linearColor != 0u ? 2.08333 : 2.94118), 0.0, 1.0);
            // Smooth knee, favor the surroundings of highlights over flat white.
            bright = bright * bright * (3.0 - 2.0 * bright);
            float strength = (pc.effects & 32u) != 0u ? 0.075 : 0.19;
            c += avg * (strength * bright * pc.nativeGlow) * max(vec3(0.0), 1.0 - c);
        }
    }

    if ((pc.effects & 128u) != 0u && pc.motionQuality != 0u) {
        // Keep the antialiasing and grade intact; soften the scene, never the HUD.
        c = mix(c, cameraMotionBlur(uv, raw.rgb), 0.78);
    }
    if ((pc.effects & 32u) != 0u) {
        vec3 glow = textureLod(bloomImage, uv, 0.0).rgb;
        c += glow * 0.40 * (1.0 - 0.50 * clamp(c, 0.0, 1.0));
    }
    if ((pc.effects & 64u) != 0u) {
        float gain = textureLod(exposureImage, vec2(0.5), 0.0).r;
        c += c * (gain - 1.0) * (1.0 - clamp(c, 0.0, 1.0));
    }
    c = clamp(c, 0.0, 1.0);
    // Convert only the center result, and only when the display format needs it.
    // Work in a perceptual approximation, not a second HDR tone mapper.
    if (pc.linearColor != 0u) c = sqrt(c);

    if ((pc.effects & 1u) != 0u) {
        float y = dot(c, LUMA);
        float mid = y * (1.0 - y);
        // Filmic S-curve on luminance, retaining local chromatic detail and endpoints.
        // Cinematic multiplier on the additional grade; native tone mapping is retained.
        const float globalGradeBoost = 1.40;
        float contrast = (y - 0.5) * mid * (0.86 * globalGradeBoost);
        // Moderate saturation in midtones; avoid clipped, neon highlights.
        float chroma = max(c.r,max(c.g,c.b))-min(c.r,min(c.g,c.b));
        // Native tone correction already colors the input. Its value may
        // modulate the extra grade, but must never cancel the global boost.
        float regionalWeight = mix(0.85, 1.0, clamp(pc.vividScale, 0.0, 1.0));
        float sat = 1.0 + globalGradeBoost * regionalWeight * (0.085 + 0.70 * mid * (1.0 - 0.65 * chroma));
        // Lift the middle tones gently while retaining black and white endpoints.
        c = vec3(y + contrast + 0.045 * mid * globalGradeBoost) + (c - vec3(y)) * sat;
        // Restrained cool shadows / warm highlights, zero at black and white.
        c += mid * globalGradeBoost * mix(vec3(-0.022, 0.004, 0.030),
                       vec3(0.039, 0.014, -0.027), y);
        // Protect the toe on the reported system driver; do not raise true black.
        if (pc.preserveShadowLuma != 0u && y > 0.0 && y < 0.35) {
            highp float floorY = y * mix(0.85, 0.0, smoothstep(0.12, 0.35, y));
            highp float gradedY = dot(max(c, vec3(0.0)), LUMA);
            if (gradedY < floorY) c += vec3(floorY - gradedY);
        }
    }

    if ((pc.effects & 8u) != 0u) {
        highp vec2 q = uv * 2.0 - 1.0;
        float edge = clamp((dot(q,q) - 0.36) * 0.81, 0.0, 1.0);
        c *= 1.0 - 0.18 * edge * edge * (3.0 - 2.0 * edge);
    }

    c = clamp(c, 0.0, 1.0);
    if (pc.linearColor != 0u) c *= c;
#ifdef ESR_SPATIAL
    c=esrLegacyGrade(c);
#endif
    outColor = vec4(c, raw.a);
}

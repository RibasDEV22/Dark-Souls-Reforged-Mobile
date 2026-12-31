#version 450
precision mediump float;
layout(set=0,binding=0) uniform sampler2D currentFrame;
layout(set=0,binding=1) uniform sampler2D previousFrame;
layout(set=0,binding=2) uniform sampler2D cachedPair;
layout(push_constant) uniform Params { highp vec2 invOutput; highp vec2 invSource; uint useCache; } pc;
layout(location=0) out vec4 outColor;
// Adapted from ZeroFG RC4 rc3_common.glsl SourceLuma (MIT).
// Copyright (c) 2026 hy300leosquizz-ctrl (ZeroFG).
float sourceLuma(sampler2D s, highp vec2 p) {
    return dot(textureLod(s,p,0.0).rgb,vec3(0.2126,0.7152,0.0722));
}
float downsample(sampler2D s,highp vec2 uv,highp vec2 o) {
    return (sourceLuma(s,uv+vec2(-o.x,-o.y))+sourceLuma(s,uv+vec2(o.x,-o.y))+
            sourceLuma(s,uv+vec2(-o.x,o.y))+sourceLuma(s,uv+vec2(o.x,o.y)))*0.25;
}
void main() {
    highp vec2 uv=gl_FragCoord.xy*pc.invOutput;
    // Four bilinear fetches per plane, 4x4 footprint for aligned extents.
    highp vec2 o=pc.invSource;
    float current=downsample(currentFrame,uv,o);
    // The previous pair's red channel is its actual current real frame.
    // Exact texel access avoids resampling an already filtered luma plane.
    float previous;
    if(pc.useCache!=0u)
        previous=texelFetch(cachedPair,ivec2(gl_FragCoord.xy),0).r;
    else
        previous=downsample(previousFrame,uv,o);
    outColor=vec4(clamp(vec2(current,previous),0.0,1.0),0.0,1.0);
}

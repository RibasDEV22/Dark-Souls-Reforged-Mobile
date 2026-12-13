#version 450
precision mediump float;
layout(set=0,binding=0) uniform sampler2D currentFrame;
layout(set=0,binding=1) uniform sampler2D previousFrame;
layout(push_constant) uniform Params { highp vec2 invOutput; highp vec2 invSource; } pc;
layout(location=0) out vec4 outColor;
// Adapted from ZeroFG RC4 rc3_common.glsl SourceLuma (MIT).
// Copyright (c) 2026 hy300leosquizz-ctrl (ZeroFG).
float sourceLuma(sampler2D s, highp vec2 p) {
    return dot(textureLod(s,p,0.0).rgb,vec3(0.2126,0.7152,0.0722));
}
vec2 pairAt(highp vec2 p) {
    return vec2(sourceLuma(currentFrame,p),sourceLuma(previousFrame,p));
}
void main() {
    highp vec2 uv=gl_FragCoord.xy*pc.invOutput;
    // Four bilinear fetches per plane, 4x4 footprint for aligned extents.
    highp vec2 o=pc.invSource;
    vec2 y=(pairAt(uv+vec2(-o.x,-o.y))+pairAt(uv+vec2(o.x,-o.y))+
            pairAt(uv+vec2(-o.x,o.y))+pairAt(uv+vec2(o.x,o.y)))*0.25;
    outColor=vec4(clamp(y,0.0,1.0),0.0,1.0);
}

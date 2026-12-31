#version 450
// Full-resolution guest depth; no filtering across silhouettes.
// R32_SFLOAT preserves the device's normalized depth without FP16 banding.
layout(set=0,binding=1) uniform highp sampler2D guestDepth;
layout(push_constant) uniform Params { uint reserved; } pc;
layout(location=0) out highp float outDepth;
void main() {
    highp ivec2 p=ivec2(gl_FragCoord.xy);
    highp float z=texelFetch(guestDepth,p,0).r;
    outDepth=(isnan(z)||isinf(z))?1.0:clamp(z,0.0,1.0);
}

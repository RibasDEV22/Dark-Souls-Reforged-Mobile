#pragma once
#include <algorithm>
#include <cmath>
namespace dsr::hle::nvn::efg {
inline float Smooth(float lo,float hi,float x) {
    const float t=std::clamp((x-lo)/(hi-lo),0.f,1.f);
    return t*t*(3.f-2.f*t);
}
// CPU reference for the shader's scalar cut decision, not GPU readback.
inline float SceneCutScore(float residual,float corr,float support,
                           float variance,float mean_delta) {
    const float cut=Smooth(0.09f,0.23f,residual)*
        (1.f-Smooth(0.10f,0.65f,corr))*(1.f-Smooth(0.20f,0.65f,support));
    const float flat=(1.f-Smooth(0.001f,0.008f,variance))*
        Smooth(0.20f,0.50f,std::fabs(mean_delta));
    return std::clamp(std::max(cut,flat),0.f,1.f);
}
struct WarpPoints { float previous,current; };
// Scalar reference for a uniform forward displacement at phase t.
inline WarpPoints UniformWarp(float uv,float d,float t) {
    t=std::clamp(t,0.f,1.f);
    return {uv-t*d,uv+(1.f-t)*d};
}
} // namespace dsr::hle::nvn::efg

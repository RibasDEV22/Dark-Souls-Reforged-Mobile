#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace dsr::hle::nvn::temporal {
// Full source-pixel displacement, current minus previous. Reserve code zero.
inline constexpr float kMotionRange=96.f;
inline constexpr float kMotionBias=128.f/255.f;
inline constexpr float kMotionScale=kMotionRange*255.f/127.f;
inline constexpr float kLegacyBias=0.5f, kLegacyScale=60.f;
inline float EncodeMotion(float v) {
    return std::clamp(v,-kMotionRange,kMotionRange)/kMotionScale+kMotionBias;
}
inline float DecodeMotion(float v) { return (v-kMotionBias)*kMotionScale; }
inline uint32_t CeilDiv(uint32_t n,uint32_t d) { return n/d+uint32_t(n%d!=0); }
struct FlowExtent {
    uint32_t luma_w,luma_h,coarse_w,coarse_h,fine_w,fine_h;
    bool reverse;
};
inline FlowExtent FlowGeometry(uint32_t w,uint32_t h,int divisor) {
    const auto d=uint32_t(std::clamp(divisor,8,16));
    return {CeilDiv(w,4),CeilDiv(h,4),CeilDiv(w,d*3),CeilDiv(h,d*3),
            CeilDiv(w,d),CeilDiv(h,d),d<16};
}
} // namespace dsr::hle::nvn::temporal

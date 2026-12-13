#pragma once
#include <array>
#include <cmath>
#include <algorithm>
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <limits>
namespace dsr::hle::nvn::enhanced_occlusion {
struct RawBounds {std::array<float,3> min{},max{};};
// Unaligned float3 positions, with exact range/stride validation. Bounds
// cover every vertex in the supplied range (including unused vertices).
inline bool ScanPositionBounds(const uint8_t* data,std::size_t bytes,uint32_t stride,
                               uint32_t count,RawBounds* out) {
    if(!data || !out || !count || stride<12 || bytes<12 ||
       uint64_t(count-1u)*stride>bytes-12) return false;
    RawBounds b;
    b.min.fill(std::numeric_limits<float>::infinity());
    b.max.fill(-std::numeric_limits<float>::infinity());
    for(uint32_t i=0;i<count;++i) {
        float p[3];std::memcpy(p,data+std::size_t(i)*stride,12);
        for(unsigned axis=0;axis<3;++axis) {
            if(!std::isfinite(p[axis])) return false;
            b.min[axis]=std::min(b.min[axis],p[axis]);b.max[axis]=std::max(b.max[axis],p[axis]);
        }
    }
    *out=b;return true;
}
struct ClipCorner { double x,y,z,w; };
enum class BoundsClass { Outside, Projected, Unknown };
struct ScreenBounds { double x0=0,y0=0,x1=0,y1=0,near_z=0; };
// Vulkan clip convention: -w<=x,y<=w and 0<=z<=w. The caller must
// supply the eight transformed corners of an independently verified
// conservative convex bound, with no shader displacement or unknown clipping.
// Near/eye plane intersections fail open instead of shrinking the bound.
inline BoundsClass ProjectBounds(const std::array<ClipCorner,8>& c,bool reverse,
                                 ScreenBounds* out) {
    if(!out) return BoundsClass::Unknown;
    unsigned common=63u;
    bool unsafe=false;
    for(const auto& v:c) {
        if(!std::isfinite(v.x)||!std::isfinite(v.y)||!std::isfinite(v.z)||!std::isfinite(v.w))
            return BoundsClass::Unknown;
        unsigned mask=(v.x < -v.w?1u:0u)|(v.x>v.w?2u:0u)|
                      (v.y < -v.w?4u:0u)|(v.y>v.w?8u:0u)|
                      (v.z<0?16u:0u)|(v.z>v.w?32u:0u);
        common&=mask;
        unsafe|=v.w<=1e-8 || v.z<=0 || v.z>=v.w;
    }
    if(common) return BoundsClass::Outside;
    if(unsafe) return BoundsClass::Unknown;
    ScreenBounds b{1,1,0,0,reverse?0.0:1.0};
    for(const auto& v:c) {
        const double x=std::clamp(v.x/v.w*.5+.5,0.0,1.0);
        const double y=std::clamp(v.y/v.w*.5+.5,0.0,1.0);
        const double z=v.z/v.w;
        b.x0=std::min(b.x0,x);b.x1=std::max(b.x1,x);
        b.y0=std::min(b.y0,y);b.y1=std::max(b.y1,y);
        b.near_z=reverse?std::max(b.near_z,z):std::min(b.near_z,z);
    }
    if(b.x0>=b.x1||b.y0>=b.y1) return BoundsClass::Unknown;
    *out=b;return BoundsClass::Projected;
}
}

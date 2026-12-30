#pragma once
#include <cstdint>
#include <algorithm>
namespace dsr::hle::nvn::esr {
constexpr uint32_t Quality(int q){return uint32_t(std::clamp(q,0,4));}
constexpr uint32_t MaxColorReads(uint32_t q){return q==0?1:q==1?5:q==2?9:13;}
constexpr uint32_t MaxDepthReads(uint32_t q){return q<3?0:4;}
constexpr float Sharpness(int s){return float(std::clamp(s,0,100))*0.01f;}
constexpr float AAStrength(int s){return float(std::clamp(s,0,100))*0.01f;}
// Avoid downsampling or unequal aspect transforms; preserve the old pipeline.
constexpr bool Extent(uint32_t sw,uint32_t sh,uint32_t dw,uint32_t dh){
    if(sw<32||sh<32||dw<sw||dh<sh||dw>4096||dh>4096||
        uint64_t(dw)*dh>uint64_t(4096)*2160||
        uint64_t(dw)>uint64_t(sw)*3||uint64_t(dh)>uint64_t(sh)*3)return false;
    const int64_t cross=int64_t(dw)*sh-int64_t(dh)*sw;
    return cross>=-int64_t(sh)*2&&cross<=int64_t(sh)*2;
}
// Spatial reconstruction is an upscaler, not a native-resolution no-op.
// At equal extents its shader intentionally returns the source sample; let
// Enhanced AA/RCAS handle that case instead of consuming their pipeline.
constexpr bool UpscaleExtent(uint32_t sw,uint32_t sh,uint32_t dw,uint32_t dh){
    return (dw>sw||dh>sh)&&Extent(sw,sh,dw,dh);
}
static_assert(!UpscaleExtent(1280,720,1280,720));
static_assert(UpscaleExtent(960,540,1920,1080));
static_assert(!UpscaleExtent(1920,1080,1280,720));
static_assert(!UpscaleExtent(640,480,1280,720));

}

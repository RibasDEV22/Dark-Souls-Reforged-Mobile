#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>
namespace dsr::hle::nvn::enhanced_occlusion {
// CPU reference for a future GPU depth pyramid. Not called by the renderer.
// Invalid/unknown depth uses far-plane values, so it cannot prove occlusion.
enum class DepthDirection { Less, Greater };
struct DepthLevel {
    uint32_t width=0,height=0;
    std::vector<float> values;
};
inline float FarDepth(DepthDirection dir) {return dir==DepthDirection::Less?1.f:0.f;}
inline float ValidDepth(float v,DepthDirection dir) {
    return std::isfinite(v)&&v>=0.f&&v<=1.f?v:FarDepth(dir);
}
inline float Farthest(float a,float b,DepthDirection dir) {
    return dir==DepthDirection::Less?std::max(a,b):std::min(a,b);
}
inline DepthLevel ReduceDepth(const DepthLevel& src,DepthDirection dir) {
    if(!src.width||!src.height||uint64_t(src.width)*src.height!=src.values.size()) return {};
    DepthLevel dst;
    dst.width=src.width/2+src.width%2;dst.height=src.height/2+src.height%2;
    dst.values.resize(std::size_t(dst.width)*dst.height);
    for(uint32_t y=0;y<dst.height;++y) for(uint32_t x=0;x<dst.width;++x) {
        float v=ValidDepth(src.values[std::size_t(y*2)*src.width+x*2],dir);
        for(uint32_t dy=0;dy<2;++dy) for(uint32_t dx=0;dx<2;++dx) {
            if(x*2+dx<src.width && y*2+dy<src.height)
                v=Farthest(v,ValidDepth(src.values[std::size_t(y*2+dy)*src.width+x*2+dx],dir),dir);
        }
        dst.values[std::size_t(y)*dst.width+x]=v;
    }
    return dst;
}
// Validate the last GPU reduction against its read-back children. The
// input is root min/max then one to four child min/max pairs. This only
// checks the tail of the pyramid, not the provenance of every source texel.
inline bool ValidatePyramidTail(const float* values,uint32_t children) {
    if(!values || !children || children>4) return false;
    const auto valid=[](float lo,float hi) {
        return std::isfinite(lo)&&std::isfinite(hi)&&lo>=0.f&&hi<=1.f&&lo<=hi;
    };
    if(!valid(values[0],values[1])) return false;
    float lo=1.f,hi=0.f;
    for(uint32_t i=0;i<children;++i) {
        const float a=values[2+2*i],b=values[3+2*i];
        if(!valid(a,b)) return false;
        lo=std::min(lo,a);hi=std::max(hi,b);
    }
    return lo==values[0]&&hi==values[1];
}
// Packed RG32 levels in root-to-finer order. Validate every parent of the
// sampled coarse chain, including odd-sized children; no source provenance.
inline bool ValidatePyramidLevels(const float* values,uint32_t texels,const uint32_t* widths,
                                  const uint32_t* heights,uint32_t levels) {
    if(!values || !widths || !heights || levels<2 || levels>4 ||
       widths[0]!=1 || heights[0]!=1 || texels>85) return false;
    uint32_t used=0,offsets[4]={};
    for(uint32_t i=0;i<levels;++i) {
        const uint32_t w=widths[i],h=heights[i];
        if(!w || !h || w>8 || h>8 || w*h>texels-used) return false;
        if(i && ((w+1)/2!=widths[i-1] || (h+1)/2!=heights[i-1])) return false;
        offsets[i]=used;used+=w*h;
    }
    if(used!=texels) return false;
    for(uint32_t i=0;i<texels;++i) {
        const float a=values[2*i],b=values[2*i+1];
        if(!std::isfinite(a)||!std::isfinite(b)||a<0.f||b>1.f||a>b) return false;
    }
    for(uint32_t i=1;i<levels;++i) {
        const uint32_t w=widths[i],h=heights[i],pw=widths[i-1],ph=heights[i-1];
        for(uint32_t y=0;y<ph;++y) for(uint32_t x=0;x<pw;++x) {
            float a=1.f,b=0.f;
            for(uint32_t dy=0;dy<2;++dy) for(uint32_t dx=0;dx<2;++dx) {
                const uint32_t cx=x*2+dx,cy=y*2+dy;
                if(cx>=w || cy>=h) continue;
                const uint32_t at=2*(offsets[i]+cy*w+cx);
                a=std::min(a,values[at]);b=std::max(b,values[at+1]);
            }
            const uint32_t parent=2*(offsets[i-1]+y*pw+x);
            if(a!=values[parent] || b!=values[parent+1]) return false;
        }
    }
    return true;
}
// Rectangle in the chosen level, half-open. Caller must conservatively
// project bounds and expand to complete covered texels. Equality is visible.
inline bool RectangleOccluded(const DepthLevel& level,DepthDirection dir,
                              uint32_t x0,uint32_t y0,uint32_t x1,uint32_t y1,
                              float nearest,float margin) {
    if(!level.width||!level.height||uint64_t(level.width)*level.height!=level.values.size()||
       x0>=x1||y0>=y1||x1>level.width||y1>level.height||
       !std::isfinite(nearest)||nearest<0.f||nearest>1.f||
       !std::isfinite(margin)||margin<0.f) return false;
    for(uint32_t y=y0;y<y1;++y) for(uint32_t x=x0;x<x1;++x) {
        const float v=ValidDepth(level.values[std::size_t(y)*level.width+x],dir);
        if(dir==DepthDirection::Less?!(nearest>v+margin):!(nearest<v-margin)) return false;
    }
    return true;
}
// CPU reference: map a half-open base-level rectangle to complete texels at
// a coarser level. Extra covered pixels can only make the test more conservative.
// The caller must supply a trusted, consistently reduced pyramid of current depth.
inline bool PyramidRectangleOccluded(const std::vector<DepthLevel>& levels,DepthDirection dir,
                                     uint32_t x0,uint32_t y0,uint32_t x1,uint32_t y1,
                                     float nearest,float margin) {
    if(levels.empty() || levels.size()>33 || x0>=x1 || y0>=y1 ||
       x1>levels.front().width || y1>levels.front().height) return false;
    uint32_t w=levels.front().width,h=levels.front().height;
    for(const auto& level:levels) {
        if(!w || !h || level.width!=w || level.height!=h ||
           uint64_t(w)*h!=level.values.size()) return false;
        w=w/2+w%2;h=h/2+h%2;
    }
    std::size_t mip=0;
    // At most four depth fetches when enough levels exist. Never round the
    // upper edge inward; odd extents and thin rectangles retain coverage.
    while(mip+1<levels.size() && (x1-x0>2u || y1-y0>2u)) {
        x0/=2;y0/=2;x1=x1/2+x1%2;y1=y1/2+y1%2;++mip;
    }
    if(x1-x0>2u || y1-y0>2u) return false;
    return RectangleOccluded(levels[mip],dir,x0,y0,x1,y1,nearest,margin);
}

}

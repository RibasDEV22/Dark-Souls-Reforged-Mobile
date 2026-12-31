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
// Explicit row-major object-to-clip matrix supplied by a verified caller.
// The renderer must NOT infer this layout from an arbitrary guest cbuffer.
inline BoundsClass TransformBounds(const RawBounds& b,const std::array<double,16>& m,
                                   bool reverse,ScreenBounds* out) {
    for(unsigned i=0;i<3;++i)
        if(!std::isfinite(b.min[i])||!std::isfinite(b.max[i])||b.min[i]>b.max[i])return BoundsClass::Unknown;
    for(double v:m) if(!std::isfinite(v)) return BoundsClass::Unknown;
    std::array<ClipCorner,8> corners{};
    for(unsigned i=0;i<8;++i) {
        const double x=i&1?b.max[0]:b.min[0],y=i&2?b.max[1]:b.min[1],z=i&4?b.max[2]:b.min[2];
        const auto row=[&](unsigned k){return m[k]*x+m[k+1]*y+m[k+2]*z+m[k+3];};
        corners[i]={row(0),row(4),row(8),row(12)};
    }
    return ProjectBounds(corners,reverse,out);
}
// Merge only independently verified, same-space bounds. Useful for BVH
// parents; an invalid child invalidates the entire group instead of vanishing.
inline bool MergeBounds(const RawBounds& a,const RawBounds& b,RawBounds* out) {
    if(!out) return false;
    RawBounds merged{};
    for(unsigned i=0;i<3;++i) {
        if(!std::isfinite(a.min[i])||!std::isfinite(a.max[i])||a.min[i]>a.max[i]||
           !std::isfinite(b.min[i])||!std::isfinite(b.max[i])||b.min[i]>b.max[i]) return false;
        merged.min[i]=std::min(a.min[i],b.min[i]);merged.max[i]=std::max(a.max[i],b.max[i]);
    }
    *out=merged;return true;
}

// Bounded offline BVH reference. Build from verified same-space AABBs only;
// no allocation or recursion in traversal. Do not call with raw vertex bounds
// from unrelated meshes. Invalid input produces an empty tree.
template<std::size_t Capacity>
class BoundsTree {
    static_assert(Capacity>0 && Capacity<=4096);
    struct Node { RawBounds bounds{};uint32_t left=0,right=0,id=0;bool leaf=false; };
    std::array<Node,2*Capacity-1> nodes_{};
    std::array<uint32_t,Capacity> ids_{};
    uint32_t used_=0,leaves_=0;
    uint32_t BuildRange(const RawBounds* input,uint32_t first,uint32_t last) {
        const uint32_t index=used_++;
        auto& node=nodes_[index];
        node={};node.bounds=input[ids_[first]];
        for(uint32_t i=first+1;i<last;++i) {
            RawBounds merged{};
            // Input is fully validated by Build before recursion.
            MergeBounds(node.bounds,input[ids_[i]],&merged);node.bounds=merged;
        }
        if(last-first==1u) {node.leaf=true;node.id=ids_[first];return index;}
        unsigned axis=0;
        for(unsigned i=1;i<3;++i)
            if(double(node.bounds.max[i])-node.bounds.min[i]>
               double(node.bounds.max[axis])-node.bounds.min[axis]) axis=i;
        const uint32_t mid=first+(last-first)/2u;
        std::nth_element(ids_.begin()+first,ids_.begin()+mid,ids_.begin()+last,[&](uint32_t a,uint32_t b){
            const double ca=double(input[a].min[axis])+input[a].max[axis];
            const double cb=double(input[b].min[axis])+input[b].max[axis];
            return ca==cb?a<b:ca<cb;
        });
        node.left=BuildRange(input,first,mid);node.right=BuildRange(input,mid,last);
        return index;
    }
public:
    bool Build(const RawBounds* input,uint32_t count) {
        used_=leaves_=0;
        if(!input || !count || count>Capacity) return false;
        for(uint32_t i=0;i<count;++i) {
            RawBounds valid{};
            if(!MergeBounds(input[i],input[i],&valid)) return false;
            ids_[i]=i;
        }
        BuildRange(input,0,count);leaves_=count;
        return true;
    }
    uint32_t Size() const {return used_;}
    // Refit existing topology in reverse preorder (children follow parents).
    // Invalid input invalidates the tree; never keep stale parent bounds.
    // Intended for verified dynamic bounds in the same coordinate space.
    bool Refit(const RawBounds* input,uint32_t count) {
        if(!used_ || !input || count!=leaves_) {used_=leaves_=0;return false;}
        for(uint32_t i=0;i<count;++i) {
            RawBounds valid{};
            if(!MergeBounds(input[i],input[i],&valid)){used_=leaves_=0;return false;}
        }
        for(uint32_t i=used_;i>0;--i) {
            auto& n=nodes_[i-1];
            if(n.leaf)n.bounds=input[n.id];
            else if(!MergeBounds(nodes_[n.left].bounds,nodes_[n.right].bounds,&n.bounds)){
                used_=leaves_=0;return false;
            }
        }
        return true;
    }
    // Project verified parent bounds. Outside nodes may be rejected; unknown
    // projection must visit descendants. The callback may return true ONLY
    // with current-frame conservative depth proof. A false callback yields
    // frustum-only traversal. This is not connected to gameplay.
    template<class Occluded,class Visible>
    bool Visit(const std::array<double,16>& matrix,bool reverse,Occluded occluded,Visible visible) const {
        if(!used_) return false;
        // Median splitting bounds the depth to ceil(log2(Capacity)).
        // DFS stores only one sibling per level, not every node.
        std::array<uint32_t,14> stack;
        uint32_t top=0;stack[top++]=0;
        while(top) {
            const auto& node=nodes_[stack[--top]];
            ScreenBounds projected{};
            const auto classification=TransformBounds(node.bounds,matrix,reverse,&projected);
            if(classification==BoundsClass::Outside ||
               (classification==BoundsClass::Projected && occluded(projected))) continue;
            if(node.leaf) visible(node.id);
            else {stack[top++]=node.right;stack[top++]=node.left;}
        }
        return true;
    }
};
// Previous-frame projection is only a discovery/warm-up hint. Union both
// rectangles, including the nearer depth; never use this as current depth.
inline bool SweptScreenBounds(const ScreenBounds& a,const ScreenBounds& b,bool reverse,ScreenBounds* out) {
    const auto valid=[](const ScreenBounds& v){
        return std::isfinite(v.x0)&&std::isfinite(v.y0)&&std::isfinite(v.x1)&&std::isfinite(v.y1)&&
            std::isfinite(v.near_z)&&v.x0>=0&&v.y0>=0&&v.x1<=1&&v.y1<=1&&
            v.x0<v.x1&&v.y0<v.y1&&v.near_z>=0&&v.near_z<=1;
    };
    if(!out||!valid(a)||!valid(b))return false;
    *out={std::min(a.x0,b.x0),std::min(a.y0,b.y0),std::max(a.x1,b.x1),std::max(a.y1,b.y1),
          reverse?std::max(a.near_z,b.near_z):std::min(a.near_z,b.near_z)};
    return true;
}

}

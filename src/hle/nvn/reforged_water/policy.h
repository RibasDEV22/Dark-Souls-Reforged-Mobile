#pragma once
#include <cstdint>
#include <algorithm>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace dsr::reforged_water {
inline constexpr uint32_t kVariantVersion = 12;
// The exact captured shader bytes may be reused by another executable build.
// Never use this identity to permit executable memory reads on unknown builds.
inline constexpr bool CapturedWaterPair(uint64_t vs,uint64_t fs){
    return vs==0x4c6718d0693d2a7full&&(fs==0x4d1d80bbd7e0c7b5ull||fs==0x50187202f97cd66cull||fs==0xd8e9715d0caeb234ull);
}
inline constexpr uint32_t IndependentWaterLocation(uint32_t vs_outputs,uint32_t limit){
    // Independent fragment stage consumes only this varying; repurpose an
    // existing exported location instead of requiring an extra slot.
    for(uint32_t i=0;i<std::min(limit,32u);++i)if(vs_outputs&(1u<<i))return i;
    return limit?0u:32u;
}
// Prefer a still-valid proven slot; otherwise use only a unique candidate.
// A different-size reflection is allowed when it is the sole candidate.
inline constexpr uint32_t SelectMapReflection(uint32_t mask,uint32_t aspect,uint32_t prior){
    if(prior<32&&(mask&(1u<<prior)))return prior; // Reacquire only a unique alternative if the old slot vanished.
    aspect&=mask;
    const uint32_t candidates=aspect?aspect:mask;
    if(!candidates||(candidates&(candidates-1u)))return 32;
    for(uint32_t i=0;i<32;++i)if(candidates&(1u<<i))return i;
    return 32;
}
// Preserve the actual floating position formats used by both full and half precision meshes.
inline constexpr bool WaterPositionFormat(int format){return format==22||format==29||format==34||format==41||format==46;}
inline constexpr uint32_t SelectNormalSlot(uint32_t reflection,bool software_depth){
    for(uint32_t s=0;s<32;++s)if(s!=reflection&&(!software_depth||s!=31))return s;
    return 32;
}
inline constexpr int PackWaterQuality(int quality,int depth_func){return std::clamp(quality,0,3)+4*std::clamp(depth_func,0,8);}
// The integer portion is the legacy ABI (quality + 4*depth function).
// The fractional bit is ignored by vertex quality thresholds and depth
// comparisons, preserving geometry while the fragment sheds optional taps.
inline constexpr float PackWaterQualityForFrame(int quality,int depth_func,bool constrained){
    return float(PackWaterQuality(quality,depth_func))+(constrained?.5f:0.f);
}
// Extra resources may never replace a live native shader binding or varying.
inline constexpr uint32_t SelectNativeMaterialSlot(uint32_t textures,uint32_t shadows,bool software_depth){
    const uint32_t used=textures|shadows|(software_depth?(1u<<31):0u);
    for(uint32_t i=0;i<32;++i)if(!(used&(1u<<i)))return i;
    return 32;
}
inline constexpr uint32_t SelectNativeMaterialLocation(uint32_t vs_outputs,uint32_t fs_inputs,uint32_t limit){
    const uint32_t used=vs_outputs|fs_inputs;
    for(uint32_t i=0;i<std::min(limit,32u);++i)if(!(used&(1u<<i)))return i;
    return 32;
}
struct Profile {
    uint64_t vs=0, fs=0;
    uint32_t textures=0, inputs=0, cbuffers=0, normal_slot=32, blend=0;
    bool Matches(uint64_t v,uint64_t f,uint32_t t,uint32_t i,uint32_t c,uint32_t b) const {
        return vs && fs && v==vs && f==fs && t==textures && i==inputs &&
            c==cbuffers && b==blend && normal_slot<32 && (textures & (1u<<normal_slot));
    }
};
// This is a manually validated local allowlist, NOT an automatic guess.
// Strict full build ID and exact masks; no wildcard or broad transparent matching.
inline std::vector<Profile> Load(const std::string& path,const std::string& build) {
    std::vector<Profile> out;
    if (build.size()!=64) return out;
    std::ifstream f(path,std::ios::binary|std::ios::ate);
    if(!f || f.tellg()>16384 || f.tellg()<0) return out;
    f.seekg(0);
    std::string line;
    while(out.size()<32 && std::getline(f,line)){
        if(line.empty() || line[0]=='#')continue;
        std::istringstream s(line);
        std::string id,encoding,extra;
        Profile p;
        if(!(s>>id>>std::hex>>p.vs>>p.fs>>p.textures>>p.inputs>>p.cbuffers>>p.blend
             >>std::dec>>p.normal_slot>>encoding) || (s>>extra))continue;
        if(id!=build || encoding!="RG_UNORM_REPEAT" || !p.vs || !p.fs ||
           p.normal_slot>=32 || !(p.textures & (1u<<p.normal_slot)))continue;
        out.push_back(p);
    }
    return out;
}
}

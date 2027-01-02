#pragma once
#include <array>
#include <cstdint>
#include <set>
#include <map>
#include <utility>

namespace dsr::enhanced_phantom {
using Pair=std::pair<uint64_t,uint64_t>;
// FUN_710045c1xx material expansion (Ghidra C 761170-761300):
// Phn_ColDif base + 0x60 * mode + {0,0x10,0x20,0x30,0x40,0x50}.
// The registration loops cover 25 groups of 0x60 through 0xa81.
// FaceEye has 24 variants (1196170-1196223). IDs are indices, not hashes.
constexpr bool BaseGhostSet(uint32_t id){
    return id==0x52||id==0x53||(id>=0x122&&id<=0x131)||id==0xa82;
}
constexpr bool ExpandedGhostSet(uint32_t id){
    return (id>=0x132&&id<=0xa81)||(id>=0xa83&&id<=0xa99);
}
struct Programs {
    std::set<Pair> pairs, excluded;
    std::set<uint64_t> vertices,fragments;
    unsigned sets=0,discovery_stage=0,handles=0,registered=0,expanded_sets=0,used_variants=0;
    void Index(){
        vertices.clear();fragments.clear();
        for(const auto& p:pairs){vertices.insert(p.first);fragments.insert(p.second);}
    }
    bool Partial(uint64_t v,uint64_t f)const{
        return v&&f&&(vertices.count(v)||fragments.count(f));
    }
    bool Matches(uint64_t v,uint64_t f)const{return v&&f&&pairs.count({v,f})&&!excluded.count({v,f});}
};
// Switch 1.0.0 only. IDs from FUN_71006e531c / FUN_7100654544.
// IDs are material indices, NOT shader hashes. Resolve live registered programs
// using the same persistent-row ABI as water, never a partial hash match.
// Rows 0..31 are supported by the native constructor (including 0x1e/0x1f).
template<class Read,class Hash>
Programs Discover(uint64_t main,Read read,Hash hash){
    Programs out;
    auto ptr=[&](uint64_t a)->uint64_t{uint64_t v=0;return a&&read(a,&v,8)&&!(v&7)?v:0;};
    auto u32=[&](uint64_t a)->uint32_t{uint32_t v=0;return a&&read(a,&v,4)?v:0;};
    if(!main||main>UINT64_MAX-0x2317588)return out;
    const auto materials=ptr(main+0x2316db0),graphics=ptr(main+0x2317588);
    if(!materials||!graphics)return out;
    out.discovery_stage=1;
    const auto registry=ptr(graphics+0x10),context=ptr(registry?registry+8:0),system=ptr(context);
    const auto manager=ptr(system?system+0x30:0),table=ptr(manager?manager+8:0);
    const auto capacity=u32(manager?manager+0x18:0);
    if(!table||!capacity||capacity>0x1000000)return out;
    out.discovery_stage=2;
    auto resolve=[&](uint32_t id)->uint64_t{
        const auto index=id&0xffffff;
        return (id&0x80000000u)&&index<capacity?ptr(table+uint64_t(index)*8):0;
    };
    // A stage is shared by many material rows. Resolve each handle once
    // per discovery scan (including unresolved handles), not once per pass.
    std::map<std::pair<uint32_t,bool>,uint64_t> stage_cache;
    auto stage=[&](uint32_t handle,bool fragment)->uint64_t{
        if(!(handle&0x80000000u)||handle==0xffffffffu)return 0;
        const auto key=std::make_pair(handle,fragment);
        auto entry=stage_cache.emplace(key,0);
        if(!entry.second)return entry.first->second;
        ++out.handles;
        const auto e=resolve(handle);if(!e)return 0;
        // 088a9ac resolves the actual stage object from entity+0x18.
        for(const auto p:{ptr(e+0x18),e,ptr(e+0x10),ptr(e+8)})
            if(p&&ptr(p)==main+(fragment?0x1b3fce8:0x1b3fca0)){
                const auto h=hash(p+0x20,fragment);
                if(h){++out.registered;entry.first->second=h;return h;}
            }
        return 0;
    };
    // Read the native used-set flags in one bounded read. 0654690 sets
    // materials+0xc27c+index to 1 whenever a material selects that variant.
    // Avoid scanning thousands of preallocated but unused sets at runtime.
    std::array<uint8_t,0xb5c> used{};
    const bool flags_ok=read(materials+0xc27c,used.data(),used.size());
    auto collect=[&](uint32_t set,bool exclude){
        const auto e=resolve(u32(materials+0x950c+uint64_t(set)*4));
        if(!e)return;
        const auto type=ptr(e);
        if(type!=main+0x1b347d8&&type!=main+0x1b34978&&type!=main+0x1b614c8)return;
        std::array<uint32_t,32*7> rows{};
        if(!read(e+0x20,rows.data(),sizeof(rows)))return;
        if(!exclude){++out.sets;if(ExpandedGhostSet(set))++out.expanded_sets;}
        auto& dest=exclude?out.excluded:out.pairs;
        for(unsigned pass=0;pass<32;++pass){
            const auto* r=rows.data()+pass*7;
            const std::array<uint64_t,2> vs={stage(r[0],false),stage(r[3],false)};
            const std::array<uint64_t,3> fs={stage(r[1],true),stage(r[4],true),stage(r[5],true)};
            for(auto v:vs)for(auto f:fs)if(v&&f)dest.emplace(v,f);
        }
    };
    collect(0x52,false);collect(0x53,false);
    for(uint32_t set=0x122;set<=0x131;++set)collect(set,false);
    collect(0xa82,false);
    // Never guess an arbitrary shader from its color. Enumerate only the
    // verified phantom registration interval, and only native-used variants.
    // Read failure falls back to the known base family instead of a broad scan.
    if(flags_ok){
        for(uint32_t set=0x132;set<=0xa99;++set){
            if(!ExpandedGhostSet(set)||!used[set])continue;
            ++out.used_variants;collect(set,false);
        }
    }
    // Neighboring generic angular-alpha families and normal character variants
    // are negative controls. A shared pair must never tint ordinary materials.
    collect(0x54,true);collect(0x55,true);
    for(uint32_t set=0x102;set<0x122;++set)collect(set,true);
    for(const auto& p:out.excluded)out.pairs.erase(p);
    out.Index();
    return out;
}
inline void Merge(Programs& next,const Programs& previous){
    next.pairs.insert(previous.pairs.begin(),previous.pairs.end());
    next.excluded.insert(previous.excluded.begin(),previous.excluded.end());
    for(const auto& p:next.excluded)next.pairs.erase(p);
    next.Index();
}
}

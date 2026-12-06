#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>
namespace dsr::reforged_water {
// Switch base build only: static mapping derived from Ghidra main.c.
// No game function calls, writes, hooks or blind shader-hash guesses.
inline bool NativeBuild(const std::string& id) {
    std::string lower=id;
    for(auto& ch:lower) if(ch>='A'&&ch<='F') ch=char(ch-'A'+'a');
    return lower=="5a797a3a5da6c4f3468cb7c84e4dde6300000000000000000000000000000000";
}
struct NativePair {uint64_t vs=0,fs=0;bool reflective=false;};
struct NativePrograms {
    std::vector<NativePair> pairs;
    uint32_t vertices=0, fragments=0;
    uint32_t stage=0, wrappers=0, handles=0, entities=0, objects=0, registered=0;
    uint32_t sets=0, set_entities=0, set_types=0, pass_handles=0;
    bool Reflective(uint64_t v,uint64_t f) const {
        bool yes=false,no=false;
        for(const auto& p:pairs)if(p.vs==v&&p.fs==f){yes|=p.reflective;no|=!p.reflective;}
        return yes&&!no;
    }
    bool Matches(uint64_t v,uint64_t f) const {
        if(!v||!f)return false;
        for(const auto& p:pairs) if(p.vs==v&&p.fs==f)return true;
        return false;
    }
};
// Resolve table entries only after the HLE has actually registered a program.
// Resolve the persistent shader-set handle for the exact surface pass (0x14).
// The temporary VS/FS wrapper arrays are not reliable during gameplay.
template<class Read,class Hash>
NativePrograms Discover(uint64_t main,Read read,Hash hash) {
    NativePrograms out;
    auto ptr=[&](uint64_t a)->uint64_t{uint64_t v=0;return a&&read(a,&v,sizeof(v))&&!(v&7)?v:0;};
    auto u32=[&](uint64_t a)->uint32_t{uint32_t v=0;return a&&read(a,&v,sizeof(v))?v:0;};
    if(!main||main>UINT64_MAX-0x2317588)return out;
    const auto materials=ptr(main+0x2316db0), graphics=ptr(main+0x2317588);
    if(!materials||!graphics)return out;
    out.stage=1;
    // Vertex/pixel creation 0x61f964 / 0x5da0e0 calls 0x66d124
    // (graphics+0x10), then 0x896494 / 0x8965c0 on object+8.
    const auto registry=ptr(graphics+0x10), context=ptr(registry?registry+8:0), system=ptr(context);
    const auto manager=ptr(system?system+0x30:0);
    const auto table=ptr(manager?manager+8:0);
    const auto capacity=u32(manager?manager+0x18:0);
    if(!table||!capacity||capacity>0x1000000)return out;
    out.stage=2;
    auto resolve=[&](uint32_t id)->uint64_t{
        const auto index=id&0xffffff;
        if(!(id&0x80000000u)||index>=capacity)return 0;
        return ptr(table+uint64_t(index)*8);
    };
    auto get=[&](uint32_t id,bool fragment)->uint64_t{
        if(!(id&0x80000000u))return 0;
        ++out.handles;
        const auto entity=resolve(id);
        if(!entity)return 0;
        ++out.entities;
        // HG stage entity holds the NVN program-owning object; require the
        // exact constructor vtable and a live HLE entry of the correct stage.
        for(const auto program:{entity,ptr(entity+0x18),ptr(entity+0x10),ptr(entity+8)}){
            if(!program||ptr(program)!=main+(fragment?0x1b3fce8:0x1b3fca0))continue;
            ++out.objects;
            const auto h=hash(program+0x20,fragment);if(h){++out.registered;return h;}
        }
        return 0;
    };
    // 0x653ad8 writes the final set ID to +0x950c + 4*set;
    // 0x654678 retrieves it. 0x89d658 copies each pass into a 0x1c-byte
    // row, with VS handle at +0x20 and FS at +0x24. 0x6327e0 and
    // 0x6332bc establish the concrete set entity types.
    // 0x6d4ab8 registers the 4 groups of 12 for both water material families.
    constexpr uint32_t surface=0x14;
    constexpr uint64_t vertexOffset=0x20+surface*0x1c;
    constexpr uint64_t fragmentOffset=0x24+surface*0x1c;
    std::vector<uint64_t> vs,fs;
    for(uint32_t set=10;set<58;++set){
        const auto id=u32(materials+0x950c+uint64_t(set)*4);
        if(!(id&0x80000000u))continue;
        ++out.sets;
        const auto entity=resolve(id);
        if(!entity)continue;
        ++out.set_entities;
        const auto type=ptr(entity);
        if(type!=main+0x1b347d8&&type!=main+0x1b34978&&type!=main+0x1b614c8)continue;
        ++out.set_types;
        const auto vid=u32(entity+vertexOffset),fid=u32(entity+fragmentOffset);
        if(!(vid&0x80000000u)||!(fid&0x80000000u))continue;
        ++out.pass_handles;
        const auto v=get(vid,false),f=get(fid,true);
        if(!v||!f)continue;
        const bool reflective=set<22||(set>=34&&set<46);
        if(std::find(vs.begin(),vs.end(),v)==vs.end())vs.push_back(v);
        if(std::find(fs.begin(),fs.end(),f)==fs.end())fs.push_back(f);
        bool duplicate=false;
        for(const auto& pair:out.pairs)duplicate|=pair.vs==v&&pair.fs==f&&pair.reflective==reflective;
        if(!duplicate)out.pairs.push_back({v,f,reflective});
    }
    out.vertices=uint32_t(vs.size());out.fragments=uint32_t(fs.size());
    return out;
}
}

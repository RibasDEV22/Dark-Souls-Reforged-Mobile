#pragma once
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
// Surface mapping in 0x6d4ab8: VS 7 or 8, FS indices 9..32.
// Water-height/mask VS indices 9..12 are deliberately excluded.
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
    auto get=[&](uint64_t entry,bool fragment)->uint64_t{
        const auto wrapper=ptr(entry);
        if(!wrapper)return 0;
        ++out.wrappers;
        const auto id=u32(wrapper+0x28), index=id&0xffffff;
        if(!(id&0x80000000u)||index>=capacity)return 0;
        ++out.handles;
        const auto entity=ptr(table+uint64_t(index)*8);
        if(!entity)return 0;
        ++out.entities;
        // The table stores an entity wrapper; check direct and bounded wrapper
        // candidates against both the constructor vtable and live HLE registration.
        for(const auto program:{entity,ptr(entity+0x18),ptr(entity+0x10),ptr(entity+8)}){
            if(!program||ptr(program)!=main+(fragment?0x1b3fce8:0x1b3fca0))continue;
            ++out.objects;
            const auto h=hash(program+0x20,fragment);if(h){++out.registered;return h;}
        }
        return 0;
    };
    std::array<uint64_t,2> vs{};
    std::array<uint64_t,24> fs{};
    for(uint32_t i=0;i<vs.size();++i){
        vs[i]=get(materials+0x10+uint64_t(7+i)*8,false);
        out.vertices+=vs[i]!=0;
    }
    for(uint32_t i=0;i<fs.size();++i){
        fs[i]=get(materials+0xf80+uint64_t(9+i)*8,true);
        out.fragments+=fs[i]!=0;
    }
    for(const auto v:vs)for(size_t i=0;i<fs.size();++i)if(v&&fs[i])out.pairs.push_back({v,fs[i],i<12});
    return out;
}
}

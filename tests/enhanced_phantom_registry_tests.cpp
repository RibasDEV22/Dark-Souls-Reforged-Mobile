#include "hle/nvn/enhanced_phantom/native_registry.h"
#include <cassert>
#include <cstring>
#include <map>
using namespace dsr::enhanced_phantom;
int main(){
    // Synthetic exact 1.0.0 registry ABI: material handles resolve to
    // persistent rows and stage wrappers contain their program at +0x18.
    constexpr uint64_t main=0x10000000,materials=0x20000000,graphics=0x21000000;
    constexpr uint64_t registry=0x22000000,context=0x23000000,system=0x24000000,manager=0x25000000,table=0x26000000;
    std::map<uint64_t,uint8_t> mem;
    auto put=[&](uint64_t addr,auto value){
        const auto* p=reinterpret_cast<const uint8_t*>(&value);
        for(size_t i=0;i<sizeof(value);++i)mem[addr+i]=p[i];
    };
    auto read=[&](uint64_t addr,void* dst,size_t n){
        auto* p=static_cast<uint8_t*>(dst);
        for(size_t i=0;i<n;++i){auto it=mem.find(addr+i);if(it==mem.end())return false;p[i]=it->second;}
        return true;
    };
    put(main+0x2316db0,materials);put(main+0x2317588,graphics);
    put(graphics+0x10,registry);put(registry+8,context);put(context,system);
    put(system+0x30,manager);put(manager+8,table);put(manager+0x18,uint32_t(32));
    const auto obj=[](unsigned n){return uint64_t(0x27000000)+n*0x1000;};
    auto entity=[&](unsigned n,uint64_t type){put(table+n*8,obj(n));put(obj(n),type);};
    auto stage=[&](unsigned n,bool fragment){
        entity(n,uint64_t(0x28000000));
        put(obj(n)+0x18,obj(n)+0x100);
        put(obj(n)+0x100,main+(fragment?0x1b3fce8:0x1b3fca0));
    };
    stage(2,false);stage(3,true);stage(4,true);stage(5,false);stage(7,true);
    auto set=[&](unsigned id,unsigned n,unsigned v,unsigned f,unsigned alt){
        entity(n,main+0x1b614c8);
        put(materials+0x950c+id*4,uint32_t(0x80000000u|n));
        for(unsigned j=0;j<32*7;++j)put(obj(n)+0x20+j*4,uint32_t(0));
        for(unsigned pass:{4u,24u}){
            auto row=obj(n)+0x20+pass*28;
            put(row,uint32_t(0x80000000u|v));put(row+4,uint32_t(0x80000000u|f));
            if(alt)put(row+16,uint32_t(0x80000000u|alt));
        }
    };
    set(0x52,1,2,3,4);
    set(0x54,6,2,4,0); // conflicting exact pair must be excluded
    set(0x182,8,5,7,0); // actual material-mode variant
    set(0x192,9,2,7,0); // unused variant must not be discovered
    for(unsigned i=0;i<0xb5c;++i)put(materials+0xc27c+i,uint8_t(0));
    put(materials+0xc27c+0x182,uint8_t(1));
    unsigned calls=0;
    auto hash=[&](uint64_t addr,bool fragment)->uint64_t{
        ++calls;
        for(unsigned n:{2u,3u,4u,5u,7u})
            if(addr==obj(n)+0x120&&fragment==(n==3||n==4||n==7))return n*100;
        return 0;
    };
    auto p=Discover(main,read,hash);
    assert(p.discovery_stage==2&&p.sets==2&&p.expanded_sets==1&&p.used_variants==1&&p.registered==5&&calls==5);
    assert(p.Matches(500,700)&&!p.Matches(200,700));
    assert(p.Matches(200,300)&&!p.Matches(200,400)&&p.excluded.count({200,400}));
    assert(!p.Matches(500,300)&&p.Partial(500,300)&&!p.Partial(999,400));
    Programs next;Merge(next,p);
    assert(next.Matches(200,300)&&next.Partial(200,999)&&!next.Matches(200,400));
    next.excluded.insert({200,300});Programs empty;Merge(empty,next);
    assert(!empty.Matches(200,300)&&!empty.Partial(200,300));
    assert(empty.Matches(500,700));
    static_assert(BaseGhostSet(0x122)&&ExpandedGhostSet(0x182)&&ExpandedGhostSet(0xa99));
    static_assert(!ExpandedGhostSet(0x121)&&!ExpandedGhostSet(0xa9a));
}

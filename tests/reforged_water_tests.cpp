#include "hle/nvn/reforged_water/policy.h"
#include "hle/nvn/reforged_water/native_registry.h"
#include "hle/nvn/reforged_water/perfect_material.h"
#include <cstring>
#include <map>
#include <cassert>
#include <cstdio>
#include <fstream>
int main(){
    using namespace dsr::reforged_water;
    const std::string build(64,'a'), path="reforged_water_profile_test.txt";
    {std::ofstream f(path);f<<build<<" 123 456 4 5 6 1 2 RG_UNORM_REPEAT\n";
     f<<build<<" 123 456 4 5 6 1 32 RG_UNORM_REPEAT\n";
     f<<build<<" 123 456 4 5 6 1 2 WRONG\n";
     f<<build<<" 123 456 4 5 6 1 2 RG_UNORM_REPEAT extra\n";}
    auto p=Load(path,build);assert(p.size()==1);
    assert(p[0].Matches(0x123,0x456,4,5,6,1));
    assert(!p[0].Matches(0x123,0x457,4,5,6,1));
    assert(!p[0].Matches(0x123,0x456,4,5,7,1));
    assert(!p[0].Matches(0x123,0x456,4,5,6,0));
    assert(Load(path,std::string(64,'b')).empty());
    std::remove(path.c_str());assert(Load(path,build).empty());
    assert(NativeBuild("5A797A3A5DA6C4F3468CB7C84E4DDE6300000000000000000000000000000000"));
    assert(!NativeBuild(build));
    // Synthetic registry: verifies pointer chain and checks actual HLE stage hashes.
    const uint64_t base=0x10000000,mat=0x20000000,gfx=0x21000000,ctx=0x22000000,sys=0x23000000,mgr=0x24000000,tab=0x25000000;
    std::map<uint64_t,uint64_t> memory;
    memory[base+0x2316db0]=mat;memory[base+0x2317588]=gfx;memory[gfx+0x10]=0x29000000;memory[0x29000000+8]=ctx;memory[ctx]=sys;memory[sys+0x30]=mgr;memory[mgr+8]=tab;memory[mgr+0x18]=64;
    auto install=[&](uint64_t address,uint32_t index,bool pixel){uint64_t wrap=0x26000000+index*0x100,entity=0x27000000+index*0x100,program=0x28000000+index*0x200;memory[address]=wrap;memory[wrap+0x28]=0x80000000u|index;memory[tab+index*8]=entity;memory[entity+0x18]=program;memory[program]=base+(pixel?0x1b3fce8:0x1b3fca0);};
    install(mat+0x10+7*8,1,false);install(mat+0xf80+9*8,2,true);
    auto read=[&](uint64_t address,void* dst,size_t n){auto it=memory.find(address);if(it==memory.end()||n>8)return false;std::memcpy(dst,&it->second,n);return true;};
    auto hash=[](uint64_t program,bool fragment)->uint64_t{return program==0x28000220&&!fragment?0x123:program==0x28000420&&fragment?0x456:0;};
    auto native=Discover(base,read,hash);assert(native.vertices==1&&native.fragments==1&&native.Matches(0x123,0x456));
    assert(native.stage==2&&native.wrappers==2&&native.handles==2&&native.entities==2&&native.objects==2&&native.registered==2);
    memory[0x28000400]=0;assert(Discover(base,read,hash).pairs.empty());
    assert(native.Reflective(0x123,0x456));
    Material m{0x123,0x456,2};assert(m.Valid());
    auto pixels=NormalPixels(128);assert(pixels.size()==128*128*4);
    auto tiny=NormalPixels(1);assert(tiny.size()==4&&tiny[2]==255);
    std::vector<uint32_t> spv={0x07230203,0,0,20,0,(4u<<16)|59u,1,10,1,(4u<<16)|71u,10,30,0,
                              (4u<<16)|71u,14,33,32,(4u<<16)|71u,15,33,33};
    assert(Remap(spv,m,8,7));assert(!Remap(spv,m,2,7));
}

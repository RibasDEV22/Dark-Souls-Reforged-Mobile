#include "hle/nvn/reforged_water/policy.h"
#include "hle/nvn/reforged_water/native_registry.h"
#include "hle/nvn/reforged_water/perfect_material.h"
#include "hle/nvn/reforged_water/vertex_waves.h"
#include <cstring>
#include <map>
#include <cassert>
#include <cstdio>
#include <fstream>
int main(){
    using namespace dsr::reforged_water;
    assert(WaterPositionFormat(29)&&WaterPositionFormat(41)&&WaterPositionFormat(34));
    assert(!WaterPositionFormat(21)&&!WaterPositionFormat(3));
    for(int q=0;q<4;++q)for(int d=0;d<=8;++d){const int packed=PackWaterQuality(q,d);assert(packed%4==q&&packed/4==d);}
    for(int q=0;q<4;++q)for(int d=0;d<=8;++d)for(bool constrained:{false,true}){
        const float packed=PackWaterQualityForFrame(q,d,constrained);
        assert(int(packed)%4==q&&int(packed*.25f)==d);
        assert((packed-float(int(packed))>=.5f)==constrained);
        const float vertexQuality=packed-4.f*float(int(packed*.25f));
        for(int threshold=0;threshold<=3;++threshold)
            assert((vertexQuality>=float(threshold))==(q>=threshold));
    }
    assert(SelectNativeMaterialSlot(0x5u,0x2u,false)==3);
    assert(SelectNativeMaterialSlot(0x7fffffffu,0,false)==31);
    assert(SelectNativeMaterialSlot(0x7fffffffu,0,true)==32);
    assert(SelectNativeMaterialSlot(0xffffffffu,0,false)==32);
    assert(SelectNativeMaterialLocation(0x5u,0x2u,4)==3);
    assert(SelectNativeMaterialLocation(0x5u,0x2u,3)==32);
    assert(SelectNativeMaterialLocation(0x7fffffffu,0,32)==31);
    assert(SelectNormalSlot(0,true)==1&&SelectNormalSlot(1,true)==0&&SelectNormalSlot(32,false)==0);
    { Material m{0x123,0x456,2};std::vector<uint32_t> v={0x07230203,0,0,20,0,(4u<<16)|59u,1,10,1,(4u<<16)|71u,10,30,0,(4u<<16)|71u,14,33,32,(4u<<16)|71u,15,33,33,(4u<<16)|71u,16,33,63};auto a=v;assert(Remap(a,m,0,7,false,true));a=v;assert(!Remap(a,m,31,7,false,true));a=v;assert(!Remap(a,m,0,7,false,false)); }
    assert(!VertexWaveDepthCompatible(3)&&!VertexWaveDepthCompatible(6));
    assert(VertexWaveDepthCompatible(2)&&VertexWaveDepthCompatible(4));
    assert(!VertexWaveTopologyCompatible(1)&&VertexWaveTopologyCompatible(4));
    WavePoint grid[25];for(unsigned z=0;z<5;++z)for(unsigned x=0;x<5;++x)grid[z*5+x]={float(x)*.25f,float(z)*.25f};
    auto bounds=MeasureWaveBounds(grid,25);assert(bounds.Valid());
    assert(!MeasureWaveBounds(grid,4).Valid());
    for(int q=0;q<=3;++q){
        float mn=1.f,mx=-1.f;
        for(int i=0;i<100;++i){
            float x=float(i%10)/9.f,z=float(i/10)/9.f,t=float(i)*.13f;
            float h=VertexWaveHeight(x,z,t,q,bounds);
            assert(std::isfinite(h)&&std::abs(h)<=kVertexAmplitude[q]+.00001f);
            assert(std::abs(h-VertexWaveHeight(x,z,t+1000.f,q,bounds))<.0001f);
            assert(std::abs(VertexWaveHeight(0,z,t,q,bounds))<.000001f);
            mn=std::min(mn,h);mx=std::max(mx,h);
        }
        assert(mn<0&&mx>0);
    }
    assert(SelectMapReflection(1u<<4,0,32)==4);
    assert(SelectMapReflection((1u<<4)|(1u<<6),1u<<6,32)==6);
    assert(SelectMapReflection((1u<<4)|(1u<<6),0,32)==32);
    assert(SelectMapReflection((1u<<4)|(1u<<6),1u<<6,4)==4);
    assert(SelectMapReflection(1u<<6,1u<<6,4)==6);
    assert(SelectMapReflection((1u<<6)|(1u<<7),0,4)==32);
    assert(SelectMapReflection(0,0,4)==32);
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
    // Temporary arrays intentionally empty (actual V1.5 device report).
    install(0x30000000,1,false);install(0x30000008,2,true);
    const uint64_t set=0x31000000;
    memory[mat+0x950c+10*4]=0x80000003;memory[tab+3*8]=set;memory[set]=base+0x1b34978;
    memory[set+0x20+0x14*0x1c]=0x80000001;
    memory[set+0x24+0x14*0x1c]=0x80000002;
    auto read=[&](uint64_t address,void* dst,size_t n){auto it=memory.find(address);if(it==memory.end()||n>8)return false;std::memcpy(dst,&it->second,n);return true;};
    auto hash=[](uint64_t program,bool fragment)->uint64_t{
        if(!fragment){if(program==0x28000220)return 0x123;if(program==0x28000820)return 0x124;if(program==0x28000e20)return 0x125;}
        else{if(program==0x28000420)return 0x456;if(program==0x28000a20)return 0x457;if(program==0x28000c20)return 0x458;if(program==0x28001020)return 0x459;}
        return 0;
    };
    auto native=Discover(base,read,hash);
    assert(native.vertices==1&&native.fragments==1&&native.Matches(0x123,0x456));
    assert(native.stage==2&&native.wrappers==0&&native.sets==1&&native.set_entities==1&&native.set_types==1&&native.pass_handles==1);
    assert(native.handles==2&&native.entities==2&&native.objects==2&&native.registered==2);
    assert(native.Reflective(0x123,0x456));
    // Persistent alternate stage slots, selected by the guest at BindProgram.
    install(0x30000010,4,false);install(0x30000018,5,true);install(0x30000020,6,true);
    memory[set+0x2c+0x14*0x1c]=0x80000004;
    memory[set+0x30+0x14*0x1c]=0x80000005;
    memory[set+0x34+0x14*0x1c]=0x80000006;
    native=Discover(base,read,hash);
    assert(native.alternate_handles==3&&native.alternate_resolved==3&&native.alternate_pairs==5);
    assert(native.pairs.size()==6&&native.vertices==2&&native.fragments==3);
    // Transient empty/partial registry must not erase exact surface identity.
    NativePrograms empty;
    RetainDiscoveredPairs(empty,native);
    assert(empty.pairs.size()==6&&empty.vertices==2&&empty.fragments==3);
    assert(empty.Matches(0x124,0x458)&&!empty.Matches(0x999,0x458));
    RetainDiscoveredPairs(empty,native);assert(empty.pairs.size()==6);
    NativePrograms conflicting;conflicting.pairs.push_back({0x123,0x456,false});
    RetainDiscoveredPairs(conflicting,native);assert(!conflicting.Reflective(0x123,0x456));
    // Primary stage temporarily unavailable; independent alternate stages survive.
    memory[set+0x20+0x14*0x1c]=0;
    auto alternateOnly=Discover(base,read,hash);
    assert(alternateOnly.Matches(0x124,0x456)&&alternateOnly.Matches(0x124,0x458));
    assert(!alternateOnly.Matches(0x123,0x456));
    memory[set+0x20+0x14*0x1c]=0x80000001;
    assert(native.Matches(0x123,0x457)&&native.Matches(0x124,0x458)&&native.Reflective(0x124,0x456));
    // No cross-set pairing or accidentally accepting a wrong-stage handle.
    install(0x30000028,7,false);install(0x30000030,8,true);
    const uint64_t other=0x32000000;
    memory[mat+0x950c+22*4]=0x80000009;memory[tab+9*8]=other;memory[other]=base+0x1b34978;
    memory[other+0x20+0x14*0x1c]=0x80000007;memory[other+0x24+0x14*0x1c]=0x80000008;
    native=Discover(base,read,hash);
    assert(native.Matches(0x125,0x459)&&!native.Reflective(0x125,0x459));
    assert(!native.Matches(0x125,0x458)&&!native.Matches(0x124,0x459));
    memory.erase(mat+0x950c+22*4);
    memory[set+0x30+0x14*0x1c]=0x80000004;
    native=Discover(base,read,hash);
    assert(native.alternate_handles==3&&native.alternate_resolved==2&&!native.Matches(0x124,0x457));
    memory.erase(set+0x2c+0x14*0x1c);memory.erase(set+0x30+0x14*0x1c);memory.erase(set+0x34+0x14*0x1c);
    memory[set+0x24+0x14*0x1c]=0;assert(Discover(base,read,hash).pairs.empty());
    memory[set+0x24+0x14*0x1c]=0x80000002;
    memory[0x28000400]=0;assert(Discover(base,read,hash).pairs.empty());
    memory[0x28000400]=base+0x1b3fce8;
    memory[set]=base+0x123456;assert(Discover(base,read,hash).pairs.empty());
    Material m{0x123,0x456,2};assert(m.Valid());
    auto pixels=NormalPixels(128);assert(pixels.size()==128*128*4);
    auto tiny=NormalPixels(1);assert(tiny.size()==4&&tiny[2]==255);
    // Verify both supplied fields survived transfer and are independently
    // packed (alpha is a normal component, not a foam/opacity channel).
    auto checksum=[](const char* s){uint32_t h=2166136261u;for(;*s;++s)h=(h^uint8_t(*s))*16777619u;return h;};
    assert(checksum(kDetailRG)==0x9a131ee1u);
    assert(checksum(kWaveRG)==0xac520f24u);
    const auto atlas=PackedNormalPixels(kPackedNormalSize),mip=PackedNormalPixels(kPackedNormalSize/2);
    assert(kPackedNormalSize==256&&kPackedNormalLevels==9);
    assert(atlas.size()==256*256*4&&mip.size()==128*128*4);
    unsigned differences=0;
    for(size_t i=0;i<atlas.size();i+=4)differences+=atlas[i]!=atlas[i+2]||atlas[i+1]!=atlas[i+3];
    assert(differences>256*256/2);
    for(unsigned c=0;c<4;++c){
        const unsigned sum=unsigned(atlas[c])+atlas[4+c]+atlas[256*4+c]+atlas[257*4+c];
        assert(mip[c]==(sum+2)/4);
    }
    const auto flat=PackedNormalPixels(1);assert(flat.size()==4);
    for(auto c:flat)assert(c>=120&&c<=136);
    assert(PackedNormalPixels(3).empty()&&PackedNormalPixels(0).empty()&&PackedNormalPixels(512).empty());
    for(unsigned level=0;level<kPackedNormalLevels;++level){
        unsigned n=kPackedNormalSize>>level;assert(PackedNormalPixels(n).size()==size_t(n)*n*4);
    }
    std::vector<uint32_t> spv={0x07230203,0,0,20,0,(4u<<16)|59u,1,10,1,(4u<<16)|71u,10,30,0,
                              (4u<<16)|71u,14,33,32,(4u<<16)|71u,15,33,33};
    assert(Remap(spv,m,8,7));assert(!Remap(spv,m,2,7));
    // Independent procedural shader has only the normal sampler; no planar
    // attachment is allowed in this ABI. Keep the reviewed profile strict.
    Material procedural{0x123,0x456,32};assert(!procedural.Valid());
    const std::vector<uint32_t> one={0x07230203,0,0,20,0,(4u<<16)|59u,1,10,1,
        (4u<<16)|71u,10,30,0,(4u<<16)|71u,15,33,33};
    auto independent=one;
    assert(Remap(independent,procedural,8,7,true));
    assert(independent[12]==7&&independent[16]==40);
    independent=one;assert(!Remap(independent,procedural,8,7));
    independent=one;assert(!Remap(independent,m,8,7,true));
    independent=one;independent.insert(independent.end(),{(4u<<16)|71u,14,33,32});
    assert(!Remap(independent,procedural,8,7,true));
}

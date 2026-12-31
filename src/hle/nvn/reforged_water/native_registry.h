#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cmath>
#include <cstring>
#include <unordered_set>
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
// The material loader can store byte, integer or floating-point color words.
// Presence means the parameter was found, not that its encoding/arity was proven.
// Keep snapshots as evidence only; do not bind one to a draw by shader hash.
struct NativeWaterMaterial {
    uint64_t wrapper=0;
    uint32_t present=0, readable=0;
    std::array<uint32_t,4> color_words{};
    float reflect_band=0, refract_band=0, wave_height=0;
    float fresnel_power=0, fresnel_bias=0, fresnel_scale=0, fade_begin=0;
    std::array<float,3> fresnel_color{};
};
template<class Read>
NativeWaterMaterial ReadNativeWaterMaterial(const std::string& build,uint64_t main,uint64_t wrapper,Read read) {
    NativeWaterMaterial out;
    if(!NativeBuild(build)||!main||main>UINT64_MAX-0x1b10b98||
       !wrapper||(wrapper&7)||wrapper>UINT64_MAX-0x528)return out;
    constexpr uint32_t waterMask=0x0f00;
    const auto material=wrapper+0x28;
    uint64_t outer=0,inner=0;
    if(!read(wrapper,&outer,sizeof(outer))||outer!=main+0x1b10b98||
       !read(material,&inner,sizeof(inner))||inner!=main+0x1b10798)return {};
    // Read the contiguous parameter block together rather than crossing
    // multiple separate reads while the game may reload the material.
    std::array<uint32_t,29> words{}, check{};
    if(!read(material+0x364,words.data(),sizeof(words))||!(words[0]&waterMask)||
       !read(material+0x364,check.data(),sizeof(check))||words!=check)return {};
    uint64_t outerAfter=0,innerAfter=0;
    if(!read(wrapper,&outerAfter,sizeof(outerAfter))||outerAfter!=outer||
       !read(material,&innerAfter,sizeof(innerAfter))||innerAfter!=inner)return {};
    out.wrapper=wrapper;out.present=words[0];
    auto scalar=[&](uint32_t mask,unsigned offset,float& value){
        if(!(out.present&mask))return;
        float v=0;const auto raw=words[(offset-0x364)/4];
        std::memcpy(&v,&raw,sizeof(v));
        if(!std::isfinite(v)||std::fpclassify(v)==FP_SUBNORMAL)return;
        value=v;out.readable|=mask;
    };
    scalar(0x100,0x3a0,out.reflect_band);
    scalar(0x200,0x3a4,out.refract_band);
    scalar(0x400,0x3a8,out.wave_height);
    if(out.present&0x800){
        std::copy_n(words.begin()+(0x3ac-0x364)/4,4,out.color_words.begin());
        out.readable|=0x800; // raw words only, no assumed color space or alpha
    }
    scalar(0x1000,0x3bc,out.fresnel_power);
    scalar(0x2000,0x3c0,out.fresnel_bias);
    scalar(0x4000,0x3c4,out.fresnel_scale);
    for(unsigned i=0;i<3;++i){
        scalar(0x8000,0x3c8+i*4,out.fresnel_color[i]);
        if(!(out.readable&0x8000))break;
        out.readable&=~0x8000u;
        if(i==2)out.readable|=0x8000;
    }
    scalar(0x10000,0x3d4,out.fade_begin);
    return out;
}
// Enumerate current registry entries, not shader-cache identities. The registry
// constructor sets 509 buckets and its nodes are the resource wrappers themselves.
// Bound all traversal, reject unexpected table size, and never retain snapshots
// across scans: unloads and scene changes can recycle guest addresses.
template<class Read>
std::vector<NativeWaterMaterial> DiscoverNativeWaterMaterials(const std::string& build,uint64_t main,Read read){
    std::vector<NativeWaterMaterial> out;
    if(!NativeBuild(build)||!main||main>UINT64_MAX-0x22fe3e8)return out;
    uint64_t manager=0,table=0;
    uint32_t count=0;
    if(!read(main+0x22fe3e8,&manager,8)||!manager||(manager&7)||manager>UINT64_MAX-0x48||
       !read(manager+0xc,&count,4)||count!=0x1fd||
       !read(manager+0x10,&table,8)||!table||(table&7)||table>UINT64_MAX-count*8)return out;
    std::array<uint64_t,0x1fd> heads{};
    if(!read(table,heads.data(),sizeof(heads)))return out;
    std::unordered_set<uint64_t> visited;
    constexpr size_t maxNodes=1024,maxWater=64;
    for(auto node:heads){
        for(unsigned depth=0;node&&depth<128;++depth){
            if((node&7)||node>UINT64_MAX-0x528||visited.size()>=maxNodes||
               !visited.insert(node).second)break;
            uint64_t type=0,next=0;
            if(!read(node,&type,8)||type!=main+0x1b10b98||!read(node+0x10,&next,8))break;
            auto material=ReadNativeWaterMaterial(build,main,node,read);
            if(material.wrapper)out.push_back(material);
            if(out.size()>=maxWater)return out;
            node=next;
        }
    }
    uint64_t currentManager=0,currentTable=0;
    if(!read(main+0x22fe3e8,&currentManager,8)||currentManager!=manager||
       !read(manager+0x10,&currentTable,8)||currentTable!=table)return {};
    return out;
}
// Material-to-draw evidence: the material-indexed render-state setters
// place these nine vec4s consecutively. Accept only an exact complete
// fingerprint in a live, original shader uniform binding, including padding
// and the reciprocal fade distance. Never select an inventory entry by hash.
struct NativeWaterDrawStyle {
    std::array<float,4> tint{}; // RGB + influence (0 = independent Vesper)
    std::array<float,4> fresnel{}; // power, bias, scale, influence
    bool Valid() const {return tint[3]>0.f||fresnel[3]>0.f;}
};
using NativeWaterFingerprint=std::array<uint32_t,36>;
struct NativeWaterSignature {NativeWaterFingerprint words{};NativeWaterDrawStyle style{};};
inline uint32_t NativeFloatWord(float value){uint32_t w;std::memcpy(&w,&value,4);return w;}
inline float NativeWordFloat(uint32_t word){float v;std::memcpy(&v,&word,4);return v;}
inline std::vector<NativeWaterSignature> NativeWaterSignatures(const std::vector<NativeWaterMaterial>& materials){
    std::vector<NativeWaterSignature> out;
    for(const auto& m:materials){
        if((m.readable&0x1ff00u)!=0x1ff00u||!std::isfinite(m.fade_begin)||m.fade_begin<=0.f)continue;
        NativeWaterSignature s;
        auto& w=s.words;
        w[0]=NativeFloatWord(m.reflect_band);w[4]=NativeFloatWord(m.refract_band);w[8]=NativeFloatWord(m.wave_height);
        std::copy(m.color_words.begin(),m.color_words.end(),w.begin()+12);
        w[16]=NativeFloatWord(m.fade_begin);w[17]=NativeFloatWord(1.f/m.fade_begin);
        if(!std::isfinite(NativeWordFloat(w[17])))continue;
        w[20]=NativeFloatWord(m.fresnel_power);w[24]=NativeFloatWord(m.fresnel_bias);w[28]=NativeFloatWord(m.fresnel_scale);
        for(unsigned i=0;i<3;++i)w[32+i]=NativeFloatWord(m.fresnel_color[i]);
        bool normalized=true;float maxChannel=0.f;
        for(unsigned i=0;i<3;++i){
            const float value=NativeWordFloat(m.color_words[i]);
            if(!std::isfinite(value)||std::fpclassify(value)==FP_SUBNORMAL||value<0.f||value>1.f){normalized=false;break;}
            s.style.tint[i]=value;maxChannel=std::max(maxChannel,value);
        }
        // Ambiguous integral/zero RGB stays independent. A normalized RGB
        // vector influences hue only; alpha semantics are not established.
        if(normalized&&maxChannel>=.0001f)s.style.tint[3]=.34f;
        if(std::isfinite(m.fresnel_power)&&m.fresnel_power>=.25f&&m.fresnel_power<=16.f&&
           std::isfinite(m.fresnel_bias)&&m.fresnel_bias>=0.f&&m.fresnel_bias<=1.f&&
           std::isfinite(m.fresnel_scale)&&m.fresnel_scale>=0.f&&m.fresnel_scale<=1.f)
            s.style.fresnel={m.fresnel_power,m.fresnel_bias,m.fresnel_scale,.25f};
        if(std::none_of(out.begin(),out.end(),[&](const auto& o){return o.words==s.words;}))out.push_back(s);
    }
    return out;
}
struct NativeWaterMatch {
    NativeWaterFingerprint words{};
    NativeWaterDrawStyle style{};
    bool found=false,ambiguous=false;
    void Add(const NativeWaterSignature& signature){
        if(found){if(words!=signature.words)ambiguous=true;return;}
        words=signature.words;style=signature.style;found=true;
    }
    NativeWaterDrawStyle Result() const {return found&&!ambiguous?style:NativeWaterDrawStyle{};}
};
// Only scan aligned vec4 candidates, with a bounded slice of a live binding.
// No persistent buffer address cache: dynamic uniform storage is reused.
inline void MatchNativeWaterBinding(const uint8_t* data,size_t size,const std::vector<NativeWaterSignature>& signatures,NativeWaterMatch& match){
    if(!data||signatures.empty()||match.ambiguous)return;
    constexpr size_t bytes=sizeof(NativeWaterFingerprint);
    size=std::min<size_t>(size,4096);
    for(size_t offset=0;offset+bytes<=size;offset+=16){
        uint32_t first=0,fade=0;std::memcpy(&first,data+offset,4);
        std::memcpy(&fade,data+offset+64,4);
        for(const auto& s:signatures){
            if(first!=s.words[0]||fade!=s.words[16])continue;
            if(std::memcmp(data+offset,s.words.data(),bytes)==0){match.Add(s);if(match.ambiguous)return;break;}
        }
    }
}
struct NativePair {uint64_t vs=0,fs=0;bool reflective=false;};
struct NativePrograms {
    std::vector<NativePair> pairs;
    uint32_t vertices=0, fragments=0;
    uint32_t stage=0, wrappers=0, handles=0, entities=0, objects=0, registered=0;
    uint32_t sets=0, set_entities=0, set_types=0, pass_handles=0;
    uint32_t alternate_handles=0, alternate_resolved=0, alternate_pairs=0;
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
// Exact hashes remain valid for the running executable even when native material
// handles temporarily unload. Never add a pair inferred from a partial match.
// Keep reflective/nonreflective conflicts conservative.
inline void RetainDiscoveredPairs(NativePrograms& next,const NativePrograms& previous){
    for(const auto& old:previous.pairs){
        if(!old.vs||!old.fs)continue;
        const bool exists=std::any_of(next.pairs.begin(),next.pairs.end(),[&](const auto& p){
            return p.vs==old.vs&&p.fs==old.fs&&p.reflective==old.reflective;
        });
        if(!exists)next.pairs.push_back(old);
    }
    std::vector<uint64_t> vertices,fragments;
    for(const auto& p:next.pairs){
        if(std::find(vertices.begin(),vertices.end(),p.vs)==vertices.end())vertices.push_back(p.vs);
        if(std::find(fragments.begin(),fragments.end(),p.fs)==fragments.end())fragments.push_back(p.fs);
    }
    next.vertices=uint32_t(vertices.size());next.fragments=uint32_t(fragments.size());
}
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
        // Alternate stages may still be registered while a primary handle is
        // temporarily unavailable. Resolve each independently within this row.
        if((vid&0x80000000u)&&(fid&0x80000000u))++out.pass_handles;
        const auto v=get(vid,false),f=get(fid,true);
        const bool reflective=set<22||(set>=34&&set<46);
        // 0x653ad8 registers three optional stage handles; 0x89d658
        // persists them after the float threshold (+0x28). 0x88a9ac
        // resolves them into render state +0x2a88/+0x2a98/+0x2aa0.
        // 0x710cfc selects these at NVN BindProgram time. Only combine
        // stages from THIS exact surface row, never from unrelated sets.
        auto alternate=[&](uint64_t offset,bool fragment)->uint64_t{
            const auto handle=u32(entity+offset+surface*0x1c);
            if(!(handle&0x80000000u))return 0;
            ++out.alternate_handles;
            const auto h=get(handle,fragment);
            if(h)++out.alternate_resolved;
            return h;
        };
        const std::array<uint64_t,2> vertices={v,alternate(0x2c,false)};
        const std::array<uint64_t,3> fragments={f,alternate(0x30,true),alternate(0x34,true)};
        for(size_t vi=0;vi<vertices.size();++vi)for(size_t fi=0;fi<fragments.size();++fi){
            const auto vh=vertices[vi],fh=fragments[fi];
            if(!vh||!fh)continue;
            if(std::find(vs.begin(),vs.end(),vh)==vs.end())vs.push_back(vh);
            if(std::find(fs.begin(),fs.end(),fh)==fs.end())fs.push_back(fh);
            bool duplicate=false;
            for(const auto& pair:out.pairs)duplicate|=pair.vs==vh&&pair.fs==fh&&pair.reflective==reflective;
            if(!duplicate){
                out.pairs.push_back({vh,fh,reflective});
                if(vi||fi)++out.alternate_pairs;
            }
        }
    }
    out.vertices=uint32_t(vs.size());out.fragments=uint32_t(fs.size());
    return out;
}
}

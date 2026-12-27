#include "hle/nvn/vesper_shader/engine.h"
#include "hle/nvn/flat_map.h"
#include "hle/nvn/reforged_water/native_registry.h"
#include "hle/nvn/reforged_water/policy.h"
#include "hle/nvn/reforged_water/perfect_material.h"
#include "hle/nvn/vesper_shader/pipeline_recipe.h"
#include "hle/nvn/vesper_shader/source_catalog.h"
#include "hle/nvn/shader/spirv_builder.h"
#include "hle/nvn/vesper_shader/patch_registry.h"
#include <cassert>
#include <cstdint>
#include <vector>
#include <cstdio>
#include <string>
using namespace dsr::hle::nvn;
static void TestFlatMapInsertDuringRetain() {
    FlatMap<uint32_t> map(32);
    auto bucket=[](uint64_t key){return size_t((key*0x9E3779B97F4A7C15ull)>>59)&31;};
    uint32_t value=1;
    for(uint64_t key=1;value<=4;++key) {
        if(bucket(key)!=0) map.Insert(key,value++);
    }
    size_t examined=0;
    assert(!map.RetainStep([](uint32_t value){return value!=999;},1,&examined));
    assert(examined==1);
    uint64_t inserted=5;
    while(bucket(inserted)!=0) ++inserted;
    map.Insert(inserted,999);
    assert(map.Find(inserted) && *map.Find(inserted)==999);
    while(!map.RetainStep([](uint32_t value){return value!=999;},3,&examined))
        assert(examined<=3);
    // An insertion behind the cursor is deferred, not lost or miscounted.
    assert(map.Find(inserted) && *map.Find(inserted)==999);
    assert(map.RetainStep([](uint32_t value){return value!=999;},map.capacity(),&examined));
    assert(!map.Find(inserted));
    assert(map.size()==4);
}

static void TestFlatMapWraparoundAndRepeatedReuse() {
    FlatMap<uint32_t> map(16);
    auto bucket=[](uint64_t key){return size_t((key*0x9E3779B97F4A7C15ull)>>60)&15;};

    // Force a collision chain to begin near the end and wrap through slot zero.
    std::vector<uint64_t> keys;
    for(uint64_t key=1;keys.size()<6;++key)
        if(bucket(key)==14) keys.push_back(key);
    for(size_t i=0;i<keys.size();++i) map.Insert(keys[i],uint32_t(i+1));
    assert(map.size()==6 && map.capacity()==16);
    assert(map.Find(keys[0]) && map.Find(keys[5]));

    // Remove entries in the middle of the wrapped probe chain.
    assert(map.RetainStep([](uint32_t value){return value!=2 && value!=4;},16));
    assert(map.size()==4);
    for(size_t i : {size_t(0),size_t(2),size_t(4),size_t(5)})
        assert(map.Find(keys[i]) && *map.Find(keys[i])==i+1);
    assert(!map.Find(keys[1]) && !map.Find(keys[3]));

    // Repeatedly reuse the earliest tombstone without breaking later collisions.
    uint64_t replacement=1000;
    for(uint32_t cycle=0;cycle<20;++cycle) {
        while(bucket(replacement)!=14) ++replacement;
        map.Insert(replacement,100+cycle);
        assert(map.Find(replacement) && *map.Find(replacement)==100+cycle);
        assert(map.Find(keys[5]) && *map.Find(keys[5])==6);
        assert(map.RetainStep([&](uint32_t value){return value<100 || value!=100+cycle;},16));
        assert(!map.Find(replacement));
        assert(map.size()==4 && map.capacity()==16);
        ++replacement;
    }
}

static void TestFlatMapGrowthAndUpdate() {
    FlatMap<uint32_t> map(16);
    auto bucket=[](uint64_t key){return size_t((key*0x9E3779B97F4A7C15ull)>>60)&15;};
    uint64_t keys[9]{};
    for(size_t target=0;target<9;++target) {
        uint64_t candidate=target;
        while(bucket(candidate)!=target) ++candidate;
        keys[target]=candidate;
        if(target<8) map.Insert(candidate,uint32_t(target));
    }
    map.Insert(keys[3],333);
    assert(map.size()==8 && *map.Find(keys[3])==333);
    map.Insert(keys[8],888);
    assert(map.capacity()==32);
    assert(map.size()==9 && *map.Find(keys[8])==888);
    for(size_t i=0;i<8;++i) {
        const uint32_t expected=i==3?333:uint32_t(i);
        assert(map.Find(keys[i]) && *map.Find(keys[i])==expected);
    }
}

static void TestFlatMapSameCapacityCompaction() {
    FlatMap<uint32_t> map(16);
    auto bucket=[](uint64_t key){return size_t((key*0x9E3779B97F4A7C15ull)>>60)&15;};
    uint64_t keys[9]{};
    for(size_t target=0;target<9;++target) {
        uint64_t candidate=target;
        while(bucket(candidate)!=target) ++candidate;
        keys[target]=candidate;
        if(target<8) map.Insert(candidate,uint32_t(target+1));
    }
    assert(map.size()==8 && map.capacity()==16);
    assert(map.RetainStep([](uint32_t value){return value>4;},16));
    assert(map.size()==4);
    // Bucket 8 is empty and does not encounter a tombstone before its first empty slot.
    map.Insert(keys[8],99);
    assert(map.capacity()==16);
    assert(map.size()==5 && map.Find(keys[8]) && *map.Find(keys[8])==99);
    for(size_t i=4;i<8;++i) assert(map.Find(keys[i]) && *map.Find(keys[i])==i+1);
}

static void TestFlatMapIncrementalRetain() {
    FlatMap<uint32_t> map(16);
    auto bucket=[](uint64_t key){return size_t((key*0x9E3779B97F4A7C15ull)>>60)&15;};
    std::vector<uint64_t> keys;
    for(uint64_t key=0;keys.size()<5;++key) if(bucket(key)==bucket(0)) keys.push_back(key);
    for(size_t i=0;i<keys.size();++i) map.Insert(keys[i],uint32_t(i+10));
    assert(map.size()==5);
    assert(map.RetainStep([](uint32_t v){return v!=11;},16));
    assert(map.size()==4);
    for(size_t i=1;i<keys.size();++i) { auto* v=map.Find(keys[i]); assert(v&&*v==i+10); }
    uint64_t replacement=keys.back()+1;
    while(bucket(replacement)!=bucket(keys[0])) ++replacement;
    map.Insert(replacement,99);
    assert(map.size()==5 && map.Find(replacement) && *map.Find(replacement)==99);
    assert(map.Find(keys[0]) && *map.Find(keys[0])==10);
    assert(map.Find(keys[4]) && *map.Find(keys[4])==14);
    for(uint64_t key=100;key<108;++key) map.Insert(key,uint32_t(key));
    assert(!map.RetainStep([](uint32_t v){return v<104;},2));
    assert(!map.RetainStep([](uint32_t v){return v<104;},2));
    assert(map.RetainStep([](uint32_t v){return v<104;},64));
    assert(map.Find(replacement) && *map.Find(replacement)==99);
    assert(!map.Find(107));
    map.Clear();
    assert(map.size()==0 && map.Find(replacement)==nullptr);
    map.Insert(7,42);
    assert(map.Find(7) && *map.Find(7)==42);
}

int main(int argc, char** argv) {
    TestFlatMapIncrementalRetain();
    TestFlatMapInsertDuringRetain();
    TestFlatMapSameCapacityCompaction();
    TestFlatMapGrowthAndUpdate();
    TestFlatMapWraparoundAndRepeatedReuse();
    assert(argc == 2);
    {
        using namespace dsr::reforged_water;
        static_assert(CapturedWaterPair(0x4c6718d0693d2a7full,0x4d1d80bbd7e0c7b5ull));
        static_assert(!CapturedWaterPair(0,0));
        static_assert(IndependentWaterLocation(0xffffffffu,16)==0);
        static_assert(IndependentWaterLocation(8,16)==3);
        static_assert(IndependentWaterLocation(0,0)==32);
        Material procedural{1,2,32};
        // Minimal synthetic SPIR-V decoration stream, no GPU needed.
        std::vector<uint32_t> words{0x07230203,0,0,0,0,0x0004003b,1,2,1,0x00040047,2,30,0};
        auto depth=words;
        depth.insert(depth.end(),{0x00040047,3,33,63});
        assert(Remap(words,procedural,32,3,true,false,true)&&words.back()==3);
        assert(Remap(depth,procedural,32,2,true,true,true)&&depth.back()==63);
        assert(!Remap(words,procedural,32,3,true,true,true));
    }
    {
        using namespace dsr::reforged_water;
        NativeWaterMaterial m{};
        m.readable=0x1ff00;m.fade_begin=8.f;m.reflect_band=.4f;m.refract_band=.2f;m.wave_height=.1f;
        m.fresnel_power=5.f;m.fresnel_bias=.1f;m.fresnel_scale=.9f;
        m.color_words={NativeFloatWord(.2f),NativeFloatWord(.5f),NativeFloatWord(.4f),NativeFloatWord(.5f)};
        const auto sig=NativeWaterSignatures({m});assert(sig.size()==1);
        std::array<uint8_t,512> buffer{};
        std::memcpy(buffer.data()+32,sig[0].words.data(),sizeof(NativeWaterFingerprint));
        NativeWaterMatch match;
        MatchNativeWaterBinding(buffer.data(),buffer.size(),sig,match);
        assert(match.Result().Valid()&&match.Result().tint[0]==.2f);
        buffer[36]=1;
        NativeWaterMatch changed;
        MatchNativeWaterBinding(buffer.data(),buffer.size(),sig,changed);
        assert(!changed.Result().Valid());
        auto other=m;other.color_words[0]=NativeFloatWord(.7f);
        const auto both=NativeWaterSignatures({m,other});assert(both.size()==2);
        std::memcpy(buffer.data()+32,both[0].words.data(),sizeof(NativeWaterFingerprint));
        std::memcpy(buffer.data()+256,both[1].words.data(),sizeof(NativeWaterFingerprint));
        NativeWaterMatch ambiguous;
        MatchNativeWaterBinding(buffer.data(),buffer.size(),both,ambiguous);
        assert(ambiguous.ambiguous&&!ambiguous.Result().Valid());
        other.readable=0;assert(NativeWaterSignatures({other}).empty());
        other=m;other.color_words={128,64,32,255};
        const auto integral=NativeWaterSignatures({other});
        assert(integral.size()==1&&integral[0].style.tint[3]==0.f);
    }
    const std::string path = argv[1];
    std::remove(path.c_str());
    // Minimal framed stream for structural pass testing (not a complete Vulkan shader).
    shader::TranslateResult r;
    r.ok = true;
    r.info.stage = shader::Stage::Fragment;
    r.info.texture_dim[3] = shader::TexDim::Cube;
    r.info.texture_array[3] = true;
    r.info.reforged_water_applied = true;
    r.info.vesper_native_material_applied = true;
    r.info.shadow_lookup_count[2] = 3;
    r.spirv = {vesper::kMagic, 0x10000, 0, 42, 0, (1u<<16), (2u<<16)|5, 9, (1u<<16)|253};
    vesper::Optimize(r);
    assert(r.spirv.size() == 6 && r.spirv.back() == ((1u<<16)|253));
    std::vector<uint32_t> key(vesper::kKeyWords, 17);
    auto encoded = vesper::Encode(key, r);
    vesper::Entry decoded;
    assert(vesper::Decode(encoded, decoded));
    assert(decoded.key == key && decoded.spirv == r.spirv);
    assert(decoded.info.stage == shader::Stage::Fragment && decoded.info.texture_dim[3] == shader::TexDim::Cube);
    assert(decoded.info.vesper_native_material_applied && decoded.info.reforged_water_applied && decoded.info.texture_array[3] && decoded.info.shadow_lookup_count[2] == 3);
    encoded[vesper::kKeyWords] = 9;
    assert(!vesper::Decode(encoded, decoded));
    {
        vesper::Cache cache;
        assert(cache.Load(path, "build-a").empty());
        cache.Record(key, r);
        cache.Stop();
        auto entries = cache.Load(path, "build-a");
        assert(entries.size() == 1 && entries[0].key == key && entries[0].spirv == r.spirv);
        assert(cache.Load(path, "build-b").empty()); // incompatible build
        cache.Record(key, r);
    }
    { // An interrupted append must never be replayed.
        FILE* f = std::fopen(path.c_str(),"ab");
        assert(f);
        std::fputc(42, f); std::fclose(f);
        vesper::Cache cache;
        assert(cache.Load(path,"build-b").empty());
    }
    auto bad = r.spirv;
    bad.back() = 253;
    assert(!vesper::StripDebug(bad));
    std::remove(path.c_str());

    // Stable pipeline recipes preserve every field consumed by the replay compiler.
    vesper::PipelineRecipe recipe;
    recipe.vs = key;
    recipe.fs = key;
    recipe.fs[0] = 42;
    recipe.dynamic_rate = 1;
    recipe.topology = 3;
    recipe.raster = {0,2,1,1};
    recipe.depth = {1,1,3,1};
    recipe.stencil = {1,2,3,4,5,6,7,0};
    recipe.depth_format = recipe.stencil_format = 129;
    recipe.bindings = {{0,32,0},{1,16,1}};
    recipe.attributes = {{1,0,106,0},{2,1,103,4}};
    recipe.colors = {37,0};
    recipe.blend = {{1,6,7,0,1,0,0,15},{0,0,0,0,0,0,0,0}};
    auto words = vesper::EncodeRecipe(recipe);
    assert(!words.empty());
    vesper::PipelineRecipe restored;
    assert(vesper::DecodeRecipe(words,restored));
    assert(vesper::EncodeRecipe(restored)==words);
    auto depth_only = recipe;
    depth_only.fs.clear();
    depth_only.colors.clear();
    depth_only.blend.clear();
    auto depth_words = vesper::EncodeRecipe(depth_only);
    assert(vesper::DecodeRecipe(depth_words,restored) && restored.fs.empty());
    auto changed = recipe;
    changed.blend[0][1] = 1;
    assert(vesper::EncodeRecipe(changed)!=words);
    changed = recipe;
    changed.attributes[0][1] = 15; // nonexistent binding
    assert(vesper::EncodeRecipe(changed).empty());
    changed = recipe;
    changed.colors[0] = 0xffffffffu;
    assert(vesper::EncodeRecipe(changed).empty());
    auto truncated = words;
    truncated.pop_back();
    assert(!vesper::DecodeRecipe(truncated,restored));
    auto excess = words;
    excess.push_back(0);
    assert(!vesper::DecodeRecipe(excess,restored));
    auto malformed = words;
    malformed[1]=2;
    assert(!vesper::DecodeRecipe(malformed,restored));
    {
        std::map<std::vector<uint32_t>, uint64_t> usage;
        usage[words] = 17;
        usage[depth_words] = 4;
        const auto snapshot = vesper::EncodeUsageSnapshot(usage);
        assert(!snapshot.empty() && snapshot.size() <= vesper::kUsageMaxBytes / 4);
        std::map<std::vector<uint32_t>, uint64_t> restored_usage;
        assert(vesper::DecodeUsageSnapshot(snapshot, restored_usage));
        assert(restored_usage == usage);
        assert(std::equal(words.begin(), words.end(), snapshot.begin() + 6)); // highest-use recipe is first
        auto corrupt_snapshot = snapshot;
        corrupt_snapshot.back() ^= 1;
        assert(!vesper::DecodeUsageSnapshot(corrupt_snapshot, restored_usage));
        auto truncated_snapshot = snapshot;
        truncated_snapshot.pop_back();
        assert(!vesper::DecodeUsageSnapshot(truncated_snapshot, restored_usage));
        auto wrong_version = snapshot;
        wrong_version[1]++;
        assert(!vesper::DecodeUsageSnapshot(wrong_version, restored_usage));
    }
    {
        vesper::PipelineJournal journal;
        assert(journal.Load(path,"compiler-a",false).empty());
        assert(journal.RecordWords(words));
        assert(journal.RecordWords(depth_words));
        journal.Stop();
        auto replay=journal.Load(path,"compiler-a",false);
        assert(replay.size()==2 && replay[0]==words && replay[1]==depth_words);
        assert(journal.Load(path,"compiler-b",false).empty());
        assert(journal.RecordWords(words));
    }
    { // corrupt recipe file must not reach Vulkan
        FILE* f=std::fopen(path.c_str(),"ab");
        assert(f);
        std::fputc(0,f);
        std::fclose(f);
        vesper::PipelineJournal journal;
        assert(journal.Load(path,"compiler-b",false).empty());
    }
    std::remove(path.c_str());

    // Exact source identity, options and startup registration are independent
    // of the generated SPIR-V fingerprint.
    std::vector<uint8_t> code(0x90,0);
    code[0x31]=4; // synthetic vertex SPH
    const uint64_t hash=vesper::SourceHash(code);
    shader::TranslateOptions opt;
    opt.gl_depth_range=false; opt.int_attrib_mask=7; opt.signed_attrib_mask=3;
    opt.vesper_position_output=2; opt.vesper_vertex_waves=true;
    opt.reforged_water_slot=3; opt.reforged_water_quality=3;
    opt.reforged_shadow_mask=0x20; opt.reforged_shadow_wide_mask=0x20;
    opt.reforged_shadow_size=2048; opt.reforged_shadow_quality=2;
    auto source_words=vesper::EncodeSource(hash,code,opt);
    assert(!source_words.empty());
    vesper::Source source;
    assert(vesper::DecodeSource(source_words,source));
    assert(source.hash==hash && source.code==code);
    assert(vesper::PackOptions(source.options)==vesper::PackOptions(opt));
    auto bad_source=source_words;
    bad_source.back()^=1;
    assert(!vesper::DecodeSource(bad_source,source));
    bad_source=source_words;
    bad_source[3+2]=7;
    assert(!vesper::DecodeSource(bad_source,source));
    assert(vesper::EncodeSource(hash+1,code,opt).empty());
    {
        vesper::SourceJournal journal;
        assert(journal.Load(path,"installed-build",false).empty());
        assert(journal.RecordWords(source_words));
        assert(journal.Flush());
        auto recovered=journal.Load(path,"installed-build",false);
        assert(recovered.size()==1 && recovered[0].code==code);
        assert(journal.Load(path,"another-game-build",false).empty());
    }
    {
        vesper::DiscoveryQueue discovery;
        assert(discovery.Submit(hash,code,0,false));
        assert(!discovery.Submit(hash,code,0,false));
        assert(!discovery.Submit(hash+1,code,0,false));
        auto list=discovery.Seal();
        assert(list.size()==1 && !list[0].options.gl_depth_range);
        assert(!discovery.Submit(hash,code,0,true));
        assert(discovery.Seal().empty());
    }
    // Real SPIR-V builder: scalar integer identities and constant folding
    // are exact modulo 2^32, while float ops and invalid shifts are not folded.
    {
        dsr::spv::Builder b;
        b.fold_integer=true;
        auto u=b.TypeUint();
        auto z=b.ConstUint(0), one=b.ConstUint(1);
        auto sum=b.OpResult(SpvOpIAdd,u,{b.ConstUint(0xfffffffeu),b.ConstUint(3)});
        assert(sum==one);
        auto ptr=b.LocalVariable(b.TypePointer(SpvStorageClassFunction,u),z);
        auto loaded=b.OpResult(SpvOpLoad,u,{ptr});
        assert(b.OpResult(SpvOpIAdd,u,{loaded,z})==loaded);
        assert(b.OpResult(SpvOpBitwiseAnd,u,{loaded,b.ConstUint(0xffffffffu)})==loaded);
        uint32_t before=b.FoldedIntegerOps();
        auto shift=b.OpResult(SpvOpShiftLeftLogical,u,{one,b.ConstUint(32)});
        assert(shift!=one && b.FoldedIntegerOps()==before);
        auto f=b.TypeFloat();
        auto a=b.ConstFloat(1.f), fz=b.ConstFloat(0.f);
        assert(b.OpResult(SpvOpFAdd,f,{a,fz})!=a && b.FoldedIntegerOps()==before);
        b.fold_integer=false;
        assert(b.OpResult(SpvOpIAdd,u,{loaded,z})!=loaded);
    }
    // Synthetic fragment EXIT smoke test of both actual translators; no game assets.
    {
        std::vector<uint8_t> shader_code(0x90,0);
        const uint32_t stage=5u<<10;
        const uint64_t exit=0xe30000000007000full;
        std::memcpy(shader_code.data()+0x30,&stage,4);
        std::memcpy(shader_code.data()+0x88,&exit,8);
        auto original=shader::Translate(shader_code.data(),shader_code.size(),{});
        auto patched=vesper::TranslatePatched(shader_code.data(),shader_code.size(),{});
        assert(original.ok && patched.ok);
        assert(vesper::ValidModule(original.spirv) && vesper::ValidModule(patched.spirv));
        assert(patched.info.stage==original.info.stage && patched.info.output_mask==original.info.output_mask);
        auto no_patches=vesper::TranslatePatched(shader_code.data(),shader_code.size(),{},0);
        assert(no_patches.spirv==original.spirv);
    }
    std::remove(path.c_str());
}

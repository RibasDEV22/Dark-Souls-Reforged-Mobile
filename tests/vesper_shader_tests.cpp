#include "hle/nvn/vesper_shader/engine.h"
#include "hle/nvn/vesper_shader/pipeline_recipe.h"
#include <cassert>
#include <cstdio>
#include <string>
using namespace dsr::hle::nvn;
int main(int argc, char** argv) {
    assert(argc == 2);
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
}

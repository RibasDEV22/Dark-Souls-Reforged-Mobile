#include "hle/nvn/vesper_shader/engine.h"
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
}

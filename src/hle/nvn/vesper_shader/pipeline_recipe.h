#pragma once
#include "hle/nvn/vesper_shader/engine.h"
#include <map>

// A canonical graphics-pipeline recipe, not a Vulkan handle or an ABI dump.
// The codec stays host-testable without Vulkan headers. Values are the exact
// normalized enum/flag fields consumed by BuildPipeline in vk_backend.cpp.
namespace dsr::hle::nvn::vesper {
struct PipelineRecipe {
    std::vector<uint32_t> vs, fs; // full persistent shader variant keys
    uint32_t dynamic_rate = 0, compatible_pass = 0, topology = 0;
    std::array<uint32_t,4> raster{}; // polygon, cull, front face, depth bias
    std::array<uint32_t,4> depth{};  // test, write, compare, stencil
    std::array<uint32_t,8> stencil{}; // front/back fail, pass, depthFail, compare
    uint32_t depth_format = 0, stencil_format = 0;
    std::vector<std::array<uint32_t,3>> bindings; // binding, stride, input rate
    std::vector<std::array<uint32_t,4>> attributes; // location, binding, format, offset
    std::vector<std::array<uint32_t,8>> blend; // enable, src/dst RGB, op, src/dst A, op, write mask
    std::vector<uint32_t> colors;
};
inline constexpr uint32_t kRecipeVersion = 1;
inline constexpr size_t kPipelineRetainedLimit = 128;
inline bool FormatValue(uint32_t f) { return f <= 184u; } // core Vulkan formats; extensions remain on-demand
inline bool ValidRecipe(const PipelineRecipe& r) {
    if (r.vs.size() != kKeyWords || (!r.fs.empty() && r.fs.size() != kKeyWords) ||
        r.dynamic_rate > 1 || r.compatible_pass > 1 || r.topology > 10 ||
        r.raster[0] > 2 || r.raster[1] > 3 || r.raster[2] > 1 || r.raster[3] > 1 ||
        r.depth[0] > 1 || r.depth[1] > 1 || r.depth[2] > 7 || r.depth[3] > 1 ||
        !FormatValue(r.depth_format) || !FormatValue(r.stencil_format) ||
        (r.depth_format && r.stencil_format && r.depth_format != r.stencil_format) ||
        r.bindings.size() > 16 || r.attributes.size() > 32 ||
        r.colors.size() > 8 || r.blend.size() != r.colors.size()) return false;
    for (uint32_t v : r.stencil) if (v > 7) return false;
    uint32_t streams = 0, locations = 0;
    for (const auto& b : r.bindings) {
        if (b[0] >= 16 || b[1] > 65536 || b[2] > 1 || ((streams >> b[0]) & 1u)) return false;
        streams |= 1u << b[0];
    }
    for (const auto& a : r.attributes) {
        if (a[0] >= 32 || a[1] >= 16 || !(streams & (1u << a[1])) ||
            !a[2] || !FormatValue(a[2]) || a[3] > 65536 || ((locations >> a[0]) & 1u)) return false;
        locations |= 1u << a[0];
    }
    for (auto c : r.colors) if (!FormatValue(c)) return false;
    for (const auto& b : r.blend) {
        if (b[0] > 1 || b[1] > 18 || b[2] > 18 || b[3] > 4 ||
            b[4] > 18 || b[5] > 18 || b[6] > 4 || b[7] > 15) return false;
    }
    return true;
}
inline std::vector<uint32_t> EncodeRecipe(const PipelineRecipe& r) {
    if (!ValidRecipe(r)) return {};
    std::vector<uint32_t> w{kRecipeVersion, uint32_t(!r.fs.empty())};
    auto add = [&](const auto& vals) { w.insert(w.end(), vals.begin(), vals.end()); };
    add(r.vs); add(r.fs);
    w.insert(w.end(), {r.dynamic_rate, r.compatible_pass, r.topology});
    add(r.raster); add(r.depth); add(r.stencil);
    w.insert(w.end(), {r.depth_format, r.stencil_format, uint32_t(r.bindings.size()),
                       uint32_t(r.attributes.size()), uint32_t(r.colors.size())});
    for (const auto& b : r.bindings) add(b);
    for (const auto& a : r.attributes) add(a);
    for (const auto& b : r.blend) add(b);
    add(r.colors);
    return w;
}
inline bool DecodeRecipe(const std::vector<uint32_t>& w, PipelineRecipe& r) {
    size_t pos = 0;
    bool ok = true;
    auto get = [&]() -> uint32_t { if (pos == w.size()) { ok = false; return 0; } return w[pos++]; };
    auto read = [&](auto& vals) { for (auto& x : vals) x = get(); };
    if (get() != kRecipeVersion) return false;
    const uint32_t frag = get();
    if (frag > 1) return false;
    r = {};
    r.vs.resize(kKeyWords); read(r.vs);
    if (frag) { r.fs.resize(kKeyWords); read(r.fs); }
    r.dynamic_rate = get(); r.compatible_pass = get(); r.topology = get();
    read(r.raster); read(r.depth); read(r.stencil);
    r.depth_format = get(); r.stencil_format = get();
    const uint32_t nb = get(), na = get(), nc = get();
    if (!ok || nb > 16 || na > 32 || nc > 8) return false;
    r.bindings.resize(nb); r.attributes.resize(na); r.blend.resize(nc); r.colors.resize(nc);
    for (auto& b : r.bindings) read(b);
    for (auto& a : r.attributes) read(a);
    for (auto& b : r.blend) read(b);
    read(r.colors);
    return ok && pos == w.size() && ValidRecipe(r);
}
struct PipelineCodec {
    using EntryType = std::vector<uint32_t>;
    static constexpr size_t MinWords = 2 + kKeyWords + 24;
    static constexpr size_t MaxWords = 512, MaxEntries = 512, MaxBytes = 2 * 1024 * 1024;
    static constexpr const char* Name = "VesperPipelineRecipes";
    static constexpr uint32_t Version = kRecipeVersion; // recipes are inputs, not compiled artifacts
    static bool Read(const std::vector<uint32_t>& words, EntryType& entry) {
        PipelineRecipe r;
        if (!DecodeRecipe(words, r)) return false;
        entry = words;
        return true;
    }
};
using PipelineJournal = Journal<PipelineCodec>;

// Bounded, host-testable usage snapshot. Counts are cumulative; recipe order is
// deterministic so equal-frequency entries retain a stable ranking.
inline constexpr uint32_t kUsageMagic = 0x56535531u; // "VSU1"
inline constexpr uint32_t kUsageVersion = 1;
inline constexpr size_t kUsageMaxEntries = 512;
inline constexpr size_t kUsageMaxBytes = 2 * 1024 * 1024;
inline std::vector<uint32_t> EncodeUsageSnapshot(
        const std::map<std::vector<uint32_t>, uint64_t>& usage) {
    std::vector<std::pair<std::vector<uint32_t>, uint64_t>> ranked;
    ranked.reserve(usage.size());
    for (const auto& entry : usage) {
        PipelineRecipe recipe;
        if (entry.second && DecodeRecipe(entry.first, recipe))
            ranked.push_back(entry);
    }
    std::stable_sort(ranked.begin(), ranked.end(), [](const auto& a, const auto& b) {
        if (a.second != b.second) return a.second > b.second;
        return a.first < b.first;
    });
    if (ranked.size() > kUsageMaxEntries) ranked.resize(kUsageMaxEntries);
    std::vector<uint32_t> words{kUsageMagic, kUsageVersion, uint32_t(ranked.size())};
    for (const auto& [recipe, count] : ranked) {
        if (words.size() + 3 + recipe.size() + 1 > kUsageMaxBytes / sizeof(uint32_t)) return {};
        words.push_back(uint32_t(count));
        words.push_back(uint32_t(count >> 32));
        words.push_back(uint32_t(recipe.size()));
        words.insert(words.end(), recipe.begin(), recipe.end());
    }
    words.push_back(Checksum(words.data(), words.size()));
    return words;
}
inline bool DecodeUsageSnapshot(const std::vector<uint32_t>& words,
                                std::map<std::vector<uint32_t>, uint64_t>& usage) {
    if (words.size() < 4 || words.size() > kUsageMaxBytes / sizeof(uint32_t) ||
        words[0] != kUsageMagic || words[1] != kUsageVersion ||
        words[2] > kUsageMaxEntries || Checksum(words.data(), words.size()-1) != words.back())
        return false;
    std::map<std::vector<uint32_t>, uint64_t> decoded;
    size_t pos = 3;
    for (uint32_t i = 0; i < words[2]; ++i) {
        if (words.size() - pos < 4) return false;
        const uint64_t count = uint64_t(words[pos]) | (uint64_t(words[pos+1]) << 32);
        const uint32_t size = words[pos+2];
        pos += 3;
        if (!count || size < PipelineCodec::MinWords || size > PipelineCodec::MaxWords ||
            size > words.size() - pos - 1) return false;
        std::vector<uint32_t> recipe(words.begin()+pos, words.begin()+pos+size);
        PipelineRecipe decoded_recipe;
        if (!DecodeRecipe(recipe, decoded_recipe) || !decoded.emplace(std::move(recipe), count).second)
            return false;
        pos += size;
    }
    if (pos != words.size()-1) return false;
    usage = std::move(decoded);
    return true;
}
} // namespace dsr::hle::nvn::vesper

#pragma once
#include "hle/nvn/vesper_shader/engine.h"
#include <cstring>
#include <set>

// Local cache of successful translation inputs, scoped to the installed game build.
// It contains no bundled game content. The independent schema lets VSE rebuild
// known variants after a compiler/optimizer update or a damaged SPIR-V cache.
namespace dsr::hle::nvn::vesper {
inline constexpr size_t kSourceMaxBytes = 256 * 1024;
inline constexpr size_t kOptionWords = 20;
inline constexpr size_t kSourceHeaderWords = 3 + kOptionWords;
inline constexpr size_t kMinSourceBytes = 0x88;
inline constexpr size_t kDiscoveryLimit = 128;
inline constexpr size_t kDiscoveryBytes = 8 * 1024 * 1024;

inline uint64_t SourceHash(const std::vector<uint8_t>& code) {
    uint64_t h = 1469598103934665603ull; // same identity as NVN ProgramSetShaders
    for (uint8_t b : code) h = (h ^ b) * 1099511628211ull;
    return h;
}
inline bool ValidSource(const std::vector<uint8_t>& code, uint64_t hash) {
    if (code.size() < kMinSourceBytes || code.size() > kSourceMaxBytes) return false;
    uint32_t sph = uint32_t(code[0x30]) | (uint32_t(code[0x31]) << 8) |
                   (uint32_t(code[0x32]) << 16) | (uint32_t(code[0x33]) << 24);
    const uint32_t stage=(sph >> 10) & 15u;
    return (stage==1 || stage==5) && SourceHash(code)==hash;
}
inline std::array<uint32_t,kOptionWords> PackOptions(const shader::TranslateOptions& o) {
    return {o.int_attrib_mask,o.signed_attrib_mask,uint32_t(o.gl_depth_range),uint32_t(o.alpha_func),
        uint32_t(o.depth_test_func),uint32_t(o.debug_outputs),o.debug_slot,o.unlit_slot,
        o.vesper_position_output,o.vesper_material_input,o.vesper_material_sampler,
        uint32_t(o.vesper_vertex_waves),o.phantom_quality,o.phantom_emission,o.reforged_water_slot,
        o.reforged_water_quality,o.reforged_shadow_mask,o.reforged_shadow_wide_mask,
        o.reforged_shadow_size,o.reforged_shadow_quality};
}
inline bool UnpackOptions(const uint32_t* w, shader::TranslateOptions& o) {
    if (w[2]>1 || w[3]>8 || w[4]>8 || w[5]>1 || w[6]>=32 || w[7]>32 ||
        w[8]>32 || w[9]>32 || w[10]>32 || w[11]>1 || w[12]>4 || w[13]>2 ||
        w[14]>32 || w[15]>4 || w[18]>16384 || w[19]>4) return false;
    o.int_attrib_mask=w[0]; o.signed_attrib_mask=w[1]; o.gl_depth_range=w[2]!=0;
    o.alpha_func=int(w[3]); o.depth_test_func=int(w[4]); o.debug_outputs=w[5]!=0;
    o.debug_slot=w[6]; o.unlit_slot=w[7]; o.vesper_position_output=w[8];
    o.vesper_material_input=w[9]; o.vesper_material_sampler=w[10];
    o.vesper_vertex_waves=w[11]!=0; o.phantom_quality=w[12]; o.phantom_emission=w[13];
    o.reforged_water_slot=w[14]; o.reforged_water_quality=w[15]; o.reforged_shadow_mask=w[16];
    o.reforged_shadow_wide_mask=w[17]; o.reforged_shadow_size=w[18]; o.reforged_shadow_quality=w[19];
    return true;
}
struct Source {
    uint64_t hash=0;
    shader::TranslateOptions options{};
    std::vector<uint8_t> code;
};
inline std::vector<uint32_t> SourceSignature(uint64_t hash, size_t size, const shader::TranslateOptions& o) {
    auto options=PackOptions(o);
    std::vector<uint32_t> words{uint32_t(hash),uint32_t(hash>>32),uint32_t(size)};
    words.insert(words.end(),options.begin(),options.end());
    return words;
}
inline std::vector<uint32_t> EncodeSource(uint64_t hash,const std::vector<uint8_t>& code,const shader::TranslateOptions& o) {
    const auto options=PackOptions(o);
    shader::TranslateOptions validated{};
    if (!UnpackOptions(options.data(),validated) || !ValidSource(code,hash)) return {};
    auto words=SourceSignature(hash,code.size(),o);
    words.resize(kSourceHeaderWords+(code.size()+3)/4,0);
    for(size_t i=0;i<code.size();++i) words[kSourceHeaderWords+i/4]|=uint32_t(code[i])<<((i%4)*8);
    return words;
}
inline bool DecodeSource(const std::vector<uint32_t>& w,Source& source) {
    if(w.size()<kSourceHeaderWords) return false;
    const size_t n=w[2];
    if(n<kMinSourceBytes || n>kSourceMaxBytes || w.size()!=kSourceHeaderWords+(n+3)/4) return false;
    source.hash=uint64_t(w[0])|(uint64_t(w[1])<<32);
    if(!UnpackOptions(w.data()+3,source.options)) return false;
    source.code.resize(n);
    for(size_t i=0;i<n;++i) source.code[i]=uint8_t(w[kSourceHeaderWords+i/4]>>((i%4)*8));
    return ValidSource(source.code,source.hash);
}
struct SourceCodec {
    using EntryType=Source;
    static constexpr size_t MinWords=kSourceHeaderWords+kMinSourceBytes/4;
    static constexpr size_t MaxWords=kSourceHeaderWords+kSourceMaxBytes/4;
    static constexpr size_t MaxEntries=2048, MaxBytes=32*1024*1024;
    static constexpr const char* Name="VesperSourceCatalog";
    static constexpr uint32_t Version=1; // independent of compiled-cache ABI/version
    static bool Read(const std::vector<uint32_t>& w,Source& s) { return DecodeSource(w,s); }
};
using SourceJournal=Journal<SourceCodec>;

// Only programs actually registered by the runtime before Vulkan initialization.
// No speculative reads of arbitrary archive bytes, and no Vulkan work on the guest thread.
class DiscoveryQueue {
    std::mutex mutex_;
    bool sealed_=false;
    size_t bytes_=0;
    std::set<std::vector<uint32_t>> seen_;
    std::vector<Source> queue_;
public:
    bool Submit(uint64_t hash,const std::vector<uint8_t>& code,int stage,bool gl_depth) {
        if(stage!=0 && stage!=1) return false;
        std::lock_guard<std::mutex> lock(mutex_);
        if(sealed_ || queue_.size()>=kDiscoveryLimit || code.size()>kDiscoveryBytes-bytes_ ||
           !ValidSource(code,hash)) return false;
        shader::TranslateOptions opt;
        if(stage==0) opt.gl_depth_range=gl_depth;
        if(!seen_.insert(SourceSignature(hash,code.size(),opt)).second) return false;
        bytes_+=code.size();
        queue_.push_back({hash,opt,code});
        return true;
    }
    std::vector<Source> Seal() {
        std::lock_guard<std::mutex> lock(mutex_);
        sealed_=true;
        seen_.clear(); bytes_=0;
        std::vector<Source> result;
        result.swap(queue_);
        return result;
    }
};
inline DiscoveryQueue startup_discovery;
} // namespace dsr::hle::nvn::vesper

#pragma once
#include "hle/nvn/vesper_shader/engine.h"

namespace dsr::hle::nvn::vesper {
enum Patch : uint32_t { IntegerFold=1u<<0, StripMetadata=1u<<1 };
struct PatchDescriptor { Patch flag; const char* name; uint32_t version; };
inline constexpr std::array<PatchDescriptor,2> kPatches{{
    {IntegerFold,"integer-fold-32",1},
    {StripMetadata,"strip-debug-metadata",1}
}};
inline constexpr uint32_t kDefaultPatches=IntegerFold|StripMetadata;

// A translator failure retries the original path. Vulkan rejection is handled
// separately by the backend, which can rerun the completely unpatched input.
inline shader::TranslateResult TranslatePatched(const uint8_t* code,size_t size,
        const shader::TranslateOptions& opt,uint32_t mask=kDefaultPatches) {
    auto r=(mask&IntegerFold)?shader::TranslateOptimized(code,size,opt):shader::Translate(code,size,opt);
    if(!r.ok && (mask&IntegerFold)) r=shader::Translate(code,size,opt);
    if(r.ok && (mask&StripMetadata)) {
        const size_t before=r.spirv.size();
        if(StripDebug(r.spirv)) r.removed_metadata_words=uint32_t(before-r.spirv.size());
    }
    return r;
}
}

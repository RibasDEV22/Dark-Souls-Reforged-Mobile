#pragma once

#include "hle/nvn/enhanced_optimization/engine.h"
#include "hle/nvn/enhanced_optimization/patch_engine.h"
#include "hle/nvn/vesper_shader/engine.h"

namespace dsr::hle::nvn::vesper {
enum Patch : uint32_t {
    IntegerFold = enhanced_optimization::IntegerFold,
    StripMetadata = enhanced_optimization::StripDebugMetadata,
};
struct PatchDescriptor {
    Patch flag;
    const char* name;
    uint32_t version;
    enhanced_optimization::PatchCategory category;
};
inline constexpr std::array<PatchDescriptor, 2> kPatches{{
    {IntegerFold, "integer-fold-32", 1, enhanced_optimization::PatchCategory::Rendering},
    {StripMetadata, "strip-debug-metadata", 1, enhanced_optimization::PatchCategory::Rendering},
}};
inline constexpr uint32_t kDefaultPatches = IntegerFold | StripMetadata;

// Translation patches are source-level SPIR-V transforms, not executable
// patches. The Vulkan compatibility gate is explicit; unsupported APIs or
// shader stages use the original translator path.
inline shader::TranslateResult TranslatePatched(const uint8_t* code, size_t size,
        const shader::TranslateOptions& opt, uint32_t mask = kDefaultPatches) {
    shader::Stage stage{};
    const bool stage_valid = shader::GetStage(code, size, &stage);
    const uint8_t stage_mask = !stage_valid ? 0 :
        stage == shader::Stage::Vertex ? enhanced_optimization::kVertexStage
                                      : enhanced_optimization::kFragmentStage;
    const auto* integer_patch = enhanced_optimization::FindPatch(IntegerFold);
    const auto* metadata_patch = enhanced_optimization::FindPatch(StripMetadata);
    const bool integer_enabled = (mask & IntegerFold) && integer_patch &&
        enhanced_optimization::PatchCompatible(*integer_patch, enhanced_optimization::kApiVulkan, stage_mask);
    const bool metadata_enabled = (mask & StripMetadata) && metadata_patch &&
        enhanced_optimization::PatchCompatible(*metadata_patch, enhanced_optimization::kApiVulkan, stage_mask);

    auto result = integer_enabled ? shader::TranslateOptimized(code, size, opt)
                                  : shader::Translate(code, size, opt);
    if (!result.ok && integer_enabled) {
        auto original = shader::Translate(code, size, opt);
        if (original.ok) {
            original.rolled_back_patch_mask |= IntegerFold;
            result = std::move(original);
            enhanced_optimization::Global().RecordPatches(0, 0, 1);
        }
    }
    if (!result.ok) return result;

    if (integer_enabled && result.folded_integer_ops) {
        result.applied_patch_mask |= IntegerFold;
        enhanced_optimization::Global().RecordPatches(1, 0, 0);
    } else if ((mask & IntegerFold) && !(result.rolled_back_patch_mask & IntegerFold)) {
        enhanced_optimization::Global().RecordPatches(0, 1, 0);
    }

    if (metadata_enabled) {
        const size_t before = result.spirv.size();
        if (StripDebug(result.spirv)) {
            result.removed_metadata_words = uint32_t(before - result.spirv.size());
            if (result.removed_metadata_words) {
                result.applied_patch_mask |= StripMetadata;
                enhanced_optimization::Global().RecordPatches(1, 0, 0);
            } else {
                enhanced_optimization::Global().RecordPatches(0, 1, 0);
            }
        } else {
            enhanced_optimization::Global().RecordPatches(0, 1, 0);
        }
    } else if (mask & StripMetadata) {
        enhanced_optimization::Global().RecordPatches(0, 1, 0);
    }
    return result;
}
} // namespace dsr::hle::nvn::vesper

#pragma once

#include "hle/nvn/enhanced_optimization/engine.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace dsr::hle::nvn::enhanced_optimization {

enum class PatchCategory : uint8_t {
    Configuration = 0,
    Resource = 1,
    Rendering = 2,
    NativeCode = 3,
};

enum class ShaderStageMask : uint8_t {
    Vertex = 1u << 0,
    Fragment = 1u << 1,
    Both = (1u << 0) | (1u << 1),
};

enum PatchFlag : uint32_t {
    IntegerFold = 1u << 0,
    StripDebugMetadata = 1u << 1,
};

struct PatchDescriptor {
    const char* id;
    PatchCategory category;
    uint32_t version;
    uint32_t api_mask;
    uint8_t stage_mask;
    bool rollback_supported;
    uint64_t integrity;
};

constexpr uint64_t PatchIntegrity(const char* id, PatchCategory category,
                                  uint32_t version, uint32_t api_mask,
                                  uint8_t stage_mask, bool rollback_supported) {
    uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; id[i]; ++i) h = (h ^ uint8_t(id[i])) * 1099511628211ull;
    const uint64_t fields[] = {
        uint64_t(category), version, api_mask, stage_mask, rollback_supported ? 1u : 0u
    };
    for (uint64_t field : fields)
        for (unsigned i = 0; i < 8; ++i)
            h = (h ^ uint8_t(field >> (i * 8))) * 1099511628211ull;
    return h;
}

inline constexpr uint32_t kApiVulkan = 1u << 0;
inline constexpr uint32_t kApiOpenGLES = 1u << 1;
inline constexpr uint8_t kVertexStage = uint8_t(ShaderStageMask::Vertex);
inline constexpr uint8_t kFragmentStage = uint8_t(ShaderStageMask::Fragment);
inline constexpr uint8_t kBothStages = uint8_t(ShaderStageMask::Both);

inline constexpr std::array<PatchDescriptor, 2> kPatchRegistry{{
    {"shader.integer-fold-32", PatchCategory::Rendering, 1, kApiVulkan, kBothStages, true,
     PatchIntegrity("shader.integer-fold-32", PatchCategory::Rendering, 1, kApiVulkan, kBothStages, true)},
    {"shader.strip-debug-metadata", PatchCategory::Rendering, 1, kApiVulkan, kBothStages, true,
     PatchIntegrity("shader.strip-debug-metadata", PatchCategory::Rendering, 1, kApiVulkan, kBothStages, true)},
}};

constexpr bool ValidatePatchDescriptor(const PatchDescriptor& patch) {
    return patch.id && patch.id[0] && patch.version != 0 && patch.api_mask != 0 &&
           patch.stage_mask != 0 && patch.integrity ==
               PatchIntegrity(patch.id, patch.category, patch.version, patch.api_mask,
                              patch.stage_mask, patch.rollback_supported);
}

constexpr bool ValidatePatchRegistry() {
    for (size_t i = 0; i < kPatchRegistry.size(); ++i) {
        if (!ValidatePatchDescriptor(kPatchRegistry[i])) return false;
        for (size_t j = i + 1; j < kPatchRegistry.size(); ++j) {
            const char* a = kPatchRegistry[i].id;
            const char* b = kPatchRegistry[j].id;
            size_t k = 0;
            while (a[k] && b[k] && a[k] == b[k]) ++k;
            if (a[k] == b[k]) return false;
        }
    }
    return true;
}
static_assert(ValidatePatchRegistry(), "Enhanced patch registry integrity check failed");

constexpr const PatchDescriptor* FindPatch(uint32_t flag) {
    if (flag == IntegerFold) return &kPatchRegistry[0];
    if (flag == StripDebugMetadata) return &kPatchRegistry[1];
    return nullptr;
}

constexpr bool PatchCompatible(const PatchDescriptor& patch, uint32_t api_mask,
                               uint8_t shader_stage_mask) {
    return shader_stage_mask != 0 && ValidatePatchDescriptor(patch) &&
           (patch.api_mask & api_mask) != 0 &&
           (patch.stage_mask & shader_stage_mask) == shader_stage_mask;
}

constexpr size_t PatchCount(PatchCategory category) {
    size_t count = 0;
    for (const auto& patch : kPatchRegistry)
        if (patch.category == category) ++count;
    return count;
}

} // namespace dsr::hle::nvn::enhanced_optimization

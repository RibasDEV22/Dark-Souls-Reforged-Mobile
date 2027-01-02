#pragma once

#include <algorithm>
#include <cstdint>

namespace dsr::hle::nvn::anti_aliasing {

// 0 = Off, 1..9 = explicitly selected spatial mode, 10 = Adaptive.
// Adaptive policy consumes real sampled-source and destination extents.
constexpr uint32_t AdaptiveMode(uint32_t sourceWidth, uint32_t sourceHeight,
                                uint32_t outputWidth, uint32_t outputHeight,
                                bool lowPower) noexcept {
    if (!sourceWidth || !sourceHeight || !outputWidth || !outputHeight) return 3u;

    const double scaleX = double(outputWidth) / double(sourceWidth);
    const double scaleY = double(outputHeight) / double(sourceHeight);
    const double enlargement = std::max(scaleX, scaleY);
    const uint64_t sourcePixels = uint64_t(sourceWidth) * uint64_t(sourceHeight);

    uint32_t mode = 3u; // FXAA High for native or near-native output.
    if (enlargement > 1.08) {
        if (enlargement < 1.30 && sourcePixels >= 900000u) {
            mode = 6u; // Directional High for modest enlargement.
        } else if (enlargement < 1.70 && sourcePixels >= 650000u) {
            mode = 8u; // Hybrid Medium for a more demanding resolve.
        } else {
            mode = 9u; // Hybrid High for strong enlargement / small source.
        }
    }

    // Reduce only the selected tier on constrained GPUs. Explicit modes are
    // never changed by this policy.
    if (lowPower) mode = mode == 3u ? 2u : mode - 1u;
    return mode;
}

constexpr uint32_t SelectMode(int requested, uint32_t sourceWidth, uint32_t sourceHeight,
                              uint32_t outputWidth, uint32_t outputHeight,
                              bool lowPower) noexcept {
    if (requested <= 0) return 0u;
    if (requested <= 9) return uint32_t(requested);
    return AdaptiveMode(sourceWidth, sourceHeight, outputWidth, outputHeight, lowPower);
}

} // namespace dsr::hle::nvn::anti_aliasing

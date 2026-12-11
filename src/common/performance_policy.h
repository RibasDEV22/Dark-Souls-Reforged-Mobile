#pragma once
#include <cmath>
#include <algorithm>
#include <cstdint>
namespace dsr::performance {
// A gap is not representative of sustained rendering. Do not train adaptive
// decisions with resume, loading, or disabled limiter discontinuities.
constexpr int64_t kMaxWorkNs = 250'000'000;
constexpr int64_t kGpuFreshNs = 500'000'000;
constexpr bool ValidWork(int64_t ns) { return ns > 0 && ns <= kMaxWorkNs; }
constexpr bool FreshGpu(int64_t now, int64_t sampled) {
    return sampled > 0 && now >= sampled && now - sampled <= kGpuFreshNs;
}
inline bool ValidGpu(double ms) { return std::isfinite(ms) && ms > 0.0 && ms <= 1000.0; }
// The OS-selected battery game mode only changes the explicitly automatic FPS policy.
constexpr int AutoCeiling(int thermal, bool batteryGameMode) { return std::min(thermal, batteryGameMode ? 30 : 60); }
constexpr int EffectiveAutoRate(int cap, int thermal, bool batteryGameMode) {
    return std::min(cap, AutoCeiling(thermal, batteryGameMode));
}
// Skip candidate rates which would leave the externally limited rate unchanged.
constexpr int NextEffectiveLower(const int* rates, int count, int index, int ceiling) {
    const int current = std::min(rates[index], ceiling);
    for (int next = index + 1; next < count; ++next)
        if (std::min(rates[next], ceiling) < current) return next;
    return count;
}
}

#pragma once
#include <cmath>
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
}

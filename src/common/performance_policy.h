#pragma once
#include <cmath>
#include <algorithm>
#include <cstdint>
#include <cstddef>
namespace dsr::performance {
// A gap is not representative of sustained rendering. Do not train adaptive
// decisions with resume, loading, or disabled limiter discontinuities.
constexpr int64_t kMaxWorkNs = 250'000'000;
constexpr bool PrehashFits(std::size_t used,std::size_t bytes) {
    constexpr std::size_t limit=2u*1024u*1024u;
    return bytes>0 && bytes<=512u*1024u && used<=limit && bytes<=limit-used;
}
// Choreographer estimates vary by small amounts each frame. Only a real
// refresh-mode change (or loss/reacquisition of a sample) resets pacing.
constexpr bool RefreshChanged(int64_t previous,int64_t current) {
    if(previous<=0 || current<=0) return previous!=current;
    const int64_t diff=previous>current?previous-current:current-previous;
    return diff>std::max<int64_t>(250000,previous/20);
}
constexpr bool RebasePacing(int previous,int current,bool transition,int64_t work) {
    return previous!=current || transition || work<=0 || work>kMaxWorkNs;
}
constexpr int64_t kGpuFreshNs = 500'000'000;
enum class WorldActivity : int { Unknown=0, Transition=1, Gameplay=2 };
// Read only validated event-gate fields on the exact native build.
// A pending request alone or a missing actor is not a loading screen.
constexpr WorldActivity ClassifyWorld(bool gateValid, bool warp, bool pending,
                                     bool loaderA, bool loaderB, int stage, bool live) {
    if (!gateValid) return WorldActivity::Unknown;
    if ((pending && (warp || loaderA || loaderB)) ||
        (stage >= 3 && stage <= 5 && (warp || loaderA || loaderB)))
        return WorldActivity::Transition;
    if (!warp && !pending && !loaderA && !loaderB && stage == 0 && live)
        return WorldActivity::Gameplay;
    return WorldActivity::Unknown;
}
constexpr int CacheBudgetMiB(int64_t avail, int64_t threshold, int64_t total, bool low) {
    constexpr int64_t MiB=1024*1024;
    if (low) return 24;
    if (avail<=0 || threshold<=0 || total<=0 || avail>total) return 0;
    const auto headroom=avail-threshold;
    if (headroom<256*MiB) return 24;
    if (headroom<768*MiB || total<5*1024*MiB) return 48;
    return 96;
}
// Geometry is reconstructible, but its buffer may still be used by the GPU.
 // Apply this ceiling only before allocating a new buffer, never resize in flight.
constexpr int GeometryCeilingMiB(int requested,int cpuBudget) {
    return std::min(std::clamp(requested,32,512),cpuBudget<=24?64:cpuBudget<=48?128:512);
}
// Require two consecutive stable gameplay samples to leave a native transition.
// Unknown evidence is held for at most 1 second; expired observations still fail closed.
struct TransitionFilter {
    WorldActivity state=WorldActivity::Unknown;
    int stable=0;
    int64_t lastPositive=-1;
    constexpr WorldActivity Observe(WorldActivity sample,int64_t now) {
        if(sample==WorldActivity::Transition) {
            lastPositive=now;stable=0;return state=sample;
        }
        if(state==WorldActivity::Transition) {
            if(sample==WorldActivity::Gameplay) {
                if(++stable>=2) {stable=0;return state=sample;}
                return state;
            }
            stable=0;
            if(lastPositive>=0&&now>=lastPositive&&now-lastPositive<=1000)return state;
        }
        stable=0;return state=sample;
    }
};
constexpr int RecoverCacheMiB(int current,int ceiling) {
    return std::min(ceiling,std::max(24,current*2));
}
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

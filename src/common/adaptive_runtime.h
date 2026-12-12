#pragma once
#include "common/performance_policy.h"
#include <atomic>
#include <chrono>

namespace dsr::performance {
// Packed single atomic: timestamp in milliseconds + state in two low bits.
// A dead/stalled observer never leaves the system in permanent loading mode.
inline std::atomic<uint64_t> world_activity{0};
inline std::atomic<int> memory_ceiling_mib{96};
// Actual loader callback is positive evidence even when the main frame
// observer has not run yet. The short lease cannot stick across a failed load.
inline std::atomic<int64_t> loader_observed_at{-1};
inline int64_t NowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}
inline void PublishWorldActivity(WorldActivity state) {
    world_activity.store((uint64_t(NowMs())<<2)|uint64_t(state),std::memory_order_release);
}
inline WorldActivity CurrentWorldActivity() {
    const auto sample=world_activity.load(std::memory_order_acquire);
    const auto at=int64_t(sample>>2), now=NowMs();
    if (!sample || now<at || now-at>3000) return WorldActivity::Unknown;
    return static_cast<WorldActivity>(sample&3);
}
inline void NoteNativeLoader() {loader_observed_at.store(NowMs(),std::memory_order_release);}
inline bool RecentNativeLoader(int64_t now) {
    const auto at=loader_observed_at.load(std::memory_order_acquire);
    return at>=0&&now>=at&&now-at<=750;
}
inline WorldActivity EffectiveWorldActivity() {
    if(RecentNativeLoader(NowMs()))return WorldActivity::Transition;
    return CurrentWorldActivity();
}
inline bool WorldTransition() {return EffectiveWorldActivity()==WorldActivity::Transition;}
inline void SetMemoryBudget(int64_t avail,int64_t threshold,int64_t total,bool low) {
    const auto next=CacheBudgetMiB(avail,threshold,total,low);
    if(next)memory_ceiling_mib.store(next,std::memory_order_relaxed);
}
}

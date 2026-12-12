#pragma once
#include "common/performance_policy.h"
#include <atomic>
#include <chrono>

namespace dsr::performance {
// Packed single atomic: timestamp in milliseconds + state in two low bits.
// A dead/stalled observer never leaves the system in permanent loading mode.
inline std::atomic<uint64_t> world_activity{0};
inline std::atomic<int> memory_ceiling_mib{96};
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
inline bool WorldTransition() {return CurrentWorldActivity()==WorldActivity::Transition;}
inline void SetMemoryBudget(int64_t avail,int64_t threshold,int64_t total,bool low) {
    const auto next=CacheBudgetMiB(avail,threshold,total,low);
    if(next)memory_ceiling_mib.store(next,std::memory_order_relaxed);
}
}

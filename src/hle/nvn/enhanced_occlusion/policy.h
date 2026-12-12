#pragma once
#include <cstdint>
namespace dsr::hle::nvn::enhanced_occlusion {
enum class Action { Draw, Probe, Skip };
struct History {
    uint32_t last_seen=0, last_probe=0, result_frame=0;
    uint8_t zeros=0;
    bool seen=false, probed=false, pending=false, ready=false, consumed=true;
};
inline constexpr uint32_t kMaxAge=4, kMaxEntries=1024;
inline constexpr uint32_t kWindowFrames=60, kPauseFrames=300;
inline constexpr uint32_t kDrawBytes=64u<<10;
inline constexpr uint32_t kMissCooldown=4, kVisibleCooldown=32;
inline constexpr uint32_t RetryPause(uint32_t poor) {
    return poor==0u?60u:poor==1u?120u:kPauseFrames;
}
// Reserve at most half for recently hidden candidates; always leave a cold
// discovery slot, even when the adaptive GPU query budget drops to one.
inline constexpr bool ColdAllowed(uint32_t used,uint32_t cap,uint32_t hot) {
    const uint32_t reserve=hot<cap/2u?hot:cap/2u;
    return used<cap-reserve;
}
inline constexpr bool VisibleCooldown(const History& h,uint32_t frame) {
    return h.ready && !h.pending && !h.zeros && frame-h.result_frame<kVisibleCooldown;
}
inline constexpr bool HotCandidate(const History& h,uint32_t frame) {
    return h.seen && frame-h.last_seen<=1u &&
           (h.pending || (h.ready && h.zeros && frame-h.result_frame<=kMaxAge));
}
inline constexpr uint32_t MaxQueries(bool performance) { return performance?8u:4u; }
inline constexpr uint32_t AttemptLimit(bool performance) { return performance?48u:24u; }
inline constexpr uint32_t ByteLimit(bool performance) { return (performance?256u:128u)<<10; }
inline constexpr uint64_t TimeLimitNs(bool performance) { return performance?180000u:100000u; }
// Yield is an inexpensive proxy, not a GPU benchmark. Suspend work when even
// the bounded trial does not omit a meaningful number of draws.
inline constexpr bool PoorYield(uint32_t attempts,uint32_t probes,uint32_t skips) {
    return (attempts>=64u && skips<4u) ||
           (probes>=16u && uint64_t(skips)*2u<probes);
}
inline Action Decide(History& h,uint32_t frame,bool performance,bool budget) {
    if(h.seen && frame==h.last_seen) return Action::Draw;
    if(!h.seen || frame-h.last_seen!=1u) h={};
    h.seen=true; h.last_seen=frame;
    if(h.pending && frame-h.last_probe>kMaxAge) {
        h.pending=false; h.ready=false; h.zeros=0;
    }
    if(h.pending) return Action::Draw;
    if(h.ready && h.zeros && frame-h.result_frame>kMaxAge) { h.ready=false; h.zeros=0; }
    if(h.ready && !h.consumed && h.zeros >= (performance?2:3)) {
        h.consumed=true; return Action::Skip;
    }
    if(!budget || (h.ready && !h.zeros && h.probed && frame-h.last_probe<16u)) return Action::Draw;
    return Action::Probe;
}
inline void Submitted(History& h,uint32_t frame) {
    h.last_probe=frame; h.probed=h.pending=true;
}
inline void Observe(History& h,uint32_t source,uint32_t now,bool available,bool visible) {
    if(!h.pending || h.last_probe!=source) return;
    h.pending=false;
    if(!available || now-source>kMaxAge) { h.ready=false; h.zeros=0; h.consumed=true; return; }
    if(visible) h.zeros=0;
    else {
        if(!h.ready || source-h.result_frame>kMaxAge) h.zeros=0;
        if(h.zeros<255) ++h.zeros;
    }
    h.ready=true; h.result_frame=source; h.consumed=visible;
}
inline uint32_t QueryBudget(bool performance,uint32_t total,uint32_t empty) {
    const uint32_t max=MaxQueries(performance);
    if(total<32u) return max;
    if(uint64_t(empty)*8u<total) return max/4u;
    if(uint64_t(empty)*3u<total) return max/2u;
    return max;
}
}

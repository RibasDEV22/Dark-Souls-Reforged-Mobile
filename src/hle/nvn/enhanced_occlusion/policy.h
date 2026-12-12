#pragma once
#include <cstdint>
namespace dsr::hle::nvn::enhanced_occlusion {
enum class Action { Draw, Probe, Skip };
struct History {
    uint32_t last_seen=0, last_probe=0, result_frame=0;
    uint8_t zeros=0;
    bool seen=false, probed=false, pending=false, ready=false, consumed=true;
};
inline constexpr uint32_t kMaxAge=4, kMaxEntries=16384;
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
    const uint32_t max=performance?256u:128u;
    if(total<32u) return max;
    if(uint64_t(empty)*8u<total) return max/4u;
    if(uint64_t(empty)*3u<total) return max/2u;
    return max;
}
}

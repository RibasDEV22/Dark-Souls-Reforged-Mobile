#pragma once
#include <cstdint>
#include <array>
#include <cstddef>
#include <cstring>
#include <limits>
namespace dsr::hle::nvn::enhanced_occlusion {
enum class Action { Draw, Probe, Skip };
struct History {
    uint32_t last_seen=0, last_probe=0, result_frame=0;
    uint8_t zeros=0;
    bool seen=false, probed=false, pending=false, ready=false, consumed=true;
};
inline constexpr uint32_t kMaxAge=4, kMaxEntries=1024;
// Four-way, fixed-capacity history cache. No allocation, rehash or global
// sweep on the render thread. A collision or saturated bucket draws normally.
template<std::size_t Entries=kMaxEntries, std::size_t Ways=4>
class HistoryCache {
    static_assert(Entries>0 && Ways>0 && Entries%Ways==0);
    static constexpr std::size_t Buckets=Entries/Ways;
    static_assert((Buckets&(Buckets-1))==0);
    struct Entry { uint64_t key=0, epoch=0; History history{}; };
    std::array<Entry,Entries> entries_{};
    uint64_t epoch_=1;
    std::size_t occupied_=0;
    static std::size_t Base(uint64_t key) {
        key^=key>>33;key*=0xff51afd7ed558ccdull;
        key^=key>>33;key*=0xc4ceb9fe1a85ec53ull;key^=key>>33;
        return std::size_t(key&(Buckets-1))*Ways;
    }
public:
    History* Find(uint64_t key) {
        const auto base=Base(key);
        for(std::size_t i=0;i<Ways;++i) {
            auto& e=entries_[base+i];
            if(e.epoch==epoch_ && e.key==key) return &e.history;
        }
        return nullptr;
    }
    History* FindOrInsert(uint64_t key,uint32_t frame) {
        const auto base=Base(key);
        Entry* free=nullptr;
        Entry* old=nullptr;
        for(std::size_t i=0;i<Ways;++i) {
            auto& e=entries_[base+i];
            if(e.epoch!=epoch_) {if(!free) free=&e;continue;}
            if(e.key==key) return &e.history;
            // Never replace recent or in-flight evidence. Expired probes
            // cannot authorize skips even if a late result subsequently arrives.
            const auto age=frame-e.history.last_seen;
            const uint32_t expiry=e.history.probed?40u:8u;
            if(age>expiry && (!e.history.pending || frame-e.history.last_probe>kMaxAge) &&
                (!old || age>frame-old->history.last_seen)) old=&e;
        }
        auto* e=free?free:old;
        if(!e) return nullptr;
        if(free) ++occupied_;
        *e=Entry{key,epoch_,{}};
        return &e->history;
    }
    void Clear() {
        if(++epoch_==0) {entries_.fill(Entry{});epoch_=1;}
        occupied_=0;
    }
    std::size_t Size() const {return occupied_;}
};
// A small exact-range memo valid only in the current memory epoch. A collision
// replaces the hint, never manufactures a hash. Every guest write/list boundary
// advances the epoch; no table sweep or allocation is necessary.
template<std::size_t Entries>
class RangeMemo {
    static_assert(Entries>0 && (Entries&(Entries-1))==0);
    struct Entry { uint64_t addr=0, bytes=0, epoch=0, hash=0; };
    std::array<Entry,Entries> entries_{};
    static std::size_t Slot(uint64_t a,uint64_t n) {
        uint64_t x=(a>>3)^(n*0x9e3779b97f4a7c15ull);
        x^=x>>33;x*=0xff51afd7ed558ccdull;x^=x>>33;
        return std::size_t(x)&(Entries-1);
    }
public:
    bool Find(uint64_t a,uint64_t n,uint64_t epoch,uint64_t* out) const {
        const auto& e=entries_[Slot(a,n)];
        if(!epoch || e.epoch!=epoch || e.addr!=a || e.bytes!=n) return false;
        *out=e.hash;return true;
    }
    void Put(uint64_t a,uint64_t n,uint64_t epoch,uint64_t hash) {
        entries_[Slot(a,n)]={a,n,epoch,hash};
    }
};
inline constexpr uint32_t kWindowFrames=60, kPauseFrames=300;
// Mobile pressure affects discovery only. Freshly verified hidden candidates
// retain the original hard budgets; no pressure signal authorizes a skip.
struct MobilePressure {
    uint32_t tier=0, slow=0, fast=0;
    void Update(bool severe,bool strained,bool calm) {
        if(severe) {tier=2;slow=fast=0;return;}
        if(strained) {
            fast=0;
            if(++slow>=8u) {if(tier<2u) ++tier;slow=0;}
        } else if(calm) {
            slow=0;
            if(++fast>=60u) {if(tier) --tier;fast=0;}
        } else {slow=fast=0;}
    }
};
inline constexpr uint32_t ColdCap(uint32_t cap,uint32_t pressure,bool tile) {
    if(!cap || !pressure) return cap;
    const uint32_t divisor=pressure>=2u?4u:(tile?3u:2u);
    const uint32_t reduced=cap/divisor;
    return reduced?reduced:1u;
}
// Re-check the final exact classification, not just the cheap route hint.
// Cold admission cannot borrow the hot reservation if the exact key changed.
inline constexpr bool QueryAdmitted(uint32_t total,uint32_t hot_used,uint32_t cap,
                                    uint32_t cold_cap,uint32_t reserved,bool hot) {
    if(total>=cap || hot_used>total) return false;
    if(hot) return true;
    const uint32_t reserve=reserved<cap/2u?reserved:cap/2u;
    const uint32_t cold=total-hot_used;
    return cold<cold_cap && cold<cap-reserve;
}
// Audits share the existing submission pool, preserving water diagnostics
// and ordinary visibility queries. No audit result can authorize a skip.
inline constexpr bool AuditAdmitted(uint32_t frame_audits,uint32_t used,uint32_t capacity) {
    return frame_audits<2u && capacity>2u && used<capacity-2u;
}
enum class AuditResult { Unavailable, Hidden, Visible };
inline constexpr AuditResult ClassifyAudit(bool available,uint64_t samples) {
    return !available?AuditResult::Unavailable:samples?AuditResult::Visible:AuditResult::Hidden;
}
// Negative evidence only: a positive audit may protect a shader pair,
// never authorize a skip. Bounded session-local cache, no allocations.
// On saturation keep existing protections and decline new insertions.
template<std::size_t Capacity=64>
class AuditProtection {
    static_assert(Capacity>0);
    struct Entry {uint64_t vs=0,fs=0;uint32_t frame=0;bool valid=false;};
    std::array<Entry,Capacity> entries_{};
    uint32_t latest_=0;
    bool any_=false;
public:
    static constexpr uint32_t Duration=600;
    bool Active(uint32_t frame) const {return any_ && frame-latest_<Duration;}
    bool Contains(uint64_t vs,uint64_t fs,uint32_t frame) const {
        if(!Active(frame)) return false;
        for(const auto& e:entries_)
            if(e.valid && e.vs==vs && e.fs==fs && frame-e.frame<Duration) return true;
        return false;
    }
    bool Protect(uint64_t vs,uint64_t fs,uint32_t frame) {
        Entry* free=nullptr;
        for(auto& e:entries_) {
            if(e.valid && e.vs==vs && e.fs==fs) {
                e.frame=frame;latest_=frame;any_=true;return true;
            }
            if(!free && (!e.valid || frame-e.frame>=Duration)) free=&e;
        }
        if(!free) return false;
        *free={vs,fs,frame,true};latest_=frame;any_=true;return true;
    }
    void Expire(uint32_t frame) {if(any_ && !Active(frame)){entries_.fill(Entry{});any_=false;}}
};
// Mix all bits before indexing a power-of-two table; low address bits
// alone cluster aligned buffers.
inline constexpr uint64_t MixIndexMemo(uint64_t hash,uint64_t address,uint32_t count,uint32_t stride) {
    uint64_t k=hash^(address*0x9e3779b97f4a7c15ull)^(uint64_t(count)<<32)^stride;
    k^=k>>33;k*=0xff51afd7ed558ccdull;k^=k>>33;k*=0xc4ceb9fe1a85ec53ull;k^=k>>33;
    return k;
}
inline constexpr uint32_t DiscoveryCost(uint32_t indices,uint32_t fragment_ops,uint32_t texture_mask) {
    // Proxy only: static shader complexity is not measured GPU time.
    const uint32_t factor=fragment_ops>=256u?4u:fragment_ops>=96u||texture_mask?2u:1u;
    return indices>UINT32_MAX/factor?UINT32_MAX:indices*factor;
}
inline constexpr uint32_t StableRoute(uint32_t previous,uint32_t age,bool same) {
    return !same||age>4u?0u:previous<8u?previous+1u:8u;
}
inline constexpr bool StableDiscovery(uint32_t stable,uint64_t tag,uint32_t frame) {
    return stable>=3u && ((uint32_t(tag)+frame)&1u)==0u;
}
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
// A pending query that is too old must not monopolize priority slots.
inline constexpr bool FreshPending(const History& h,uint32_t frame) {
    return h.pending && frame-h.last_probe<=kMaxAge;
}
inline constexpr bool VisibleCooldown(const History& h,uint32_t frame) {
    return h.ready && !h.pending && !h.zeros && frame-h.result_frame<kVisibleCooldown;
}
inline constexpr bool HotCandidate(const History& h,uint32_t frame) {
    return h.seen && frame-h.last_seen<=1u &&
           (FreshPending(h,frame) || (h.ready && h.zeros && frame-h.result_frame<=kMaxAge));
}
inline constexpr uint32_t MaxQueries(bool performance,uint32_t tier=0) {
    const uint32_t step=tier>2u?2u:tier;
    return (performance?8u:4u)+(performance?4u:2u)*step;
}
// Deterministic phase rotation; heavy draws are always discoverable, small
// draws get one opportunity in four frames. The tag is never skip evidence.
// Routes with constantly changing exact keys seldom accumulate zero results.
// Delay only future candidate discovery, never the real draw.
inline constexpr uint32_t NextChurn(uint32_t previous,uint32_t age,bool changed) {
    if(age>4u) return 0u;
    return changed?(previous<6u?previous+1u:6u):(previous?previous-1u:0u);
}
inline constexpr uint32_t ChurnCooldown(uint32_t churn) {
    return churn>=5u?8u:churn>=3u?4u:0u;
}
inline constexpr uint32_t DiscoveryPressure(uint32_t current,bool saturated) {
    // Slow hysteresis: after 3/6 saturated frames rotate an additional
    // discovery phase; a free frame reduces pressure.
    return saturated?(current<6u?current+1u:6u):(current?current-1u:0u);
}
inline constexpr bool DiscoveryEligible(uint64_t tag,uint32_t frame,uint32_t indices,uint32_t pressure=0) {
    const uint32_t base=indices>=4096u?0u:indices>=2048u?1u:2u;
    const uint32_t extra=pressure>=6u?2u:pressure>=3u?1u:0u;
    const uint32_t bits=base+extra;
    return ((uint32_t(tag)+frame)&((1u<<bits)-1u))==0;
}
template<class T>
inline bool ScanIndices(const uint8_t* data,uint32_t count,uint32_t* lo,uint32_t* hi) {
    static_assert(sizeof(T)==2 || sizeof(T)==4);
    if(!count) return false;
    uint32_t mn=UINT32_MAX,mx=0;
    for(uint32_t i=0;i<count;++i) {
        T v;std::memcpy(&v,data+std::size_t(i)*sizeof(T),sizeof(T));
        const uint32_t x=v;
        mn=x<mn?x:mn;mx=x>mx?x:mx;
    }
    if(mx==std::numeric_limits<T>::max()) return false;
    *lo=mn;*hi=mx;return true;
}
inline constexpr bool ValidConstantMask(uint32_t mask,uint32_t base) {
    if(base>=18u || (mask&~((1u<<18)-1u))) return false;
    // c[1] contains compiler literal constants, all other low slots unsupported.
    const uint32_t dynamic=mask&~((1u<<base)-1u);
    return dynamic && !(mask&((1u<<base)-1u)&~(1u<<1));
}
inline constexpr bool FitsBudget(uint64_t used,uint64_t bytes,uint64_t limit) {
    return used<=limit && bytes<=limit-used;
}
inline constexpr uint32_t IndexFallbackLimit(bool performance) {return (performance?32u:16u)<<10;}
inline constexpr uint32_t VertexFallbackLimit(bool performance) {return (performance?16u:8u)<<10;}
// Structural depth context, not a content checksum. A copy changes the
// lineage even if the source and destination addresses stay the same.
struct DepthContext {
    uint64_t copy_epoch=0, signature=0;
    uint32_t frame=0, producers=0;
    bool valid=false;
    void Copy() {++copy_epoch;}
    void Produce(uint32_t now,uint64_t shader,uint64_t index,uint32_t count) {
        if(!valid || frame!=now) {
            valid=true;frame=now;producers=0;signature=0xcbf29ce484222325ull;
        }
        signature=(signature^shader)*0x100000001b3ull;
        signature=(signature^index)*0x100000001b3ull;
        signature=(signature^count)*0x100000001b3ull;
        ++producers;
    }
    uint32_t Count(uint32_t now) const {return valid&&frame==now?producers:0u;}
    uint64_t Signature(uint32_t now) const {return valid&&frame==now?signature:0u;}
};
inline constexpr uint32_t PreflightLimit(bool performance) {return performance?2048u:1024u;}
inline constexpr bool AuditFresh(uint64_t submitted,uint64_t current,uint32_t frame,uint32_t now) {
    return submitted==current && now-frame<=kMaxAge;
}
inline constexpr uint32_t RouteLimit(bool performance) { return performance?512u:256u; }
inline constexpr uint32_t AttemptLimit(bool performance) { return performance?48u:24u; }
inline constexpr uint32_t ByteLimit(bool performance) { return (performance?256u:128u)<<10; }
inline constexpr uint64_t TimeLimitNs(bool performance) { return performance?180000u:100000u; }
inline constexpr uint64_t RouteTimeLimitNs(bool performance) {return performance?80000u:40000u;}
// Only expand after sustained savings in large draws and low measured key CPU
// cost. GPU costs are not isolated by this heuristic; retain a strict pool cap.
inline constexpr bool CanExpand(bool performance,uint32_t frames,uint32_t probes,
                                uint32_t skips,uint64_t indices,uint64_t key_ns) {
    return frames>=kWindowFrames && probes>=16u && skips>=12u &&
           uint64_t(skips)*4u>=uint64_t(probes)*3u &&
           indices>=uint64_t(skips)*2048u &&
           key_ns<=uint64_t(frames)*TimeLimitNs(performance)/2u;
}
// Yield is an inexpensive proxy, not a GPU benchmark. Suspend work when even
// the bounded trial does not omit a meaningful number of draws.
inline constexpr bool PoorYield(uint32_t attempts,uint32_t probes,uint32_t skips) {
    return (attempts>=64u && skips<4u) ||
           (probes>=16u && uint64_t(skips)*2u<probes);
}
// A handful of very expensive hidden meshes can justify continued testing
// even when draw-count yield is low. Do not let tiny skips defeat suspension.
// Back off even when expensive route discovery rejects nearly everything
// before it becomes a key attempt. This is a CPU heuristic, not GPU timing.
inline constexpr bool CpuHeavyNoYield(bool performance,uint32_t frames,uint32_t skips,
                                     uint64_t indices,uint64_t key_ns,uint64_t route_ns) {
    if(frames<kWindowFrames || skips>=4u || indices>=8192u) return false;
    const uint64_t threshold=uint64_t(frames)*(performance?35000u:20000u);
    return key_ns>=threshold || route_ns>=threshold-key_ns;
}
inline constexpr bool PoorYieldWeighted(uint32_t attempts,uint32_t probes,uint32_t skips,uint64_t saved_indices) {
    if(skips>=4u && probes>=16u && saved_indices>=uint64_t(probes)*2048u) return false;
    return PoorYield(attempts,probes,skips);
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
inline bool Observe(History& h,uint32_t source,uint32_t now,bool available,bool visible) {
    if(!h.pending || h.last_probe!=source) return false;
    h.pending=false;
    if(!available || now-source>kMaxAge) { h.ready=false; h.zeros=0; h.consumed=true; return false; }
    if(visible) h.zeros=0;
    else {
        if(!h.ready || source-h.result_frame>kMaxAge) h.zeros=0;
        if(h.zeros<255) ++h.zeros;
    }
    h.ready=true; h.result_frame=source; h.consumed=visible;
    return true;
}
inline uint32_t QueryBudget(bool performance,uint32_t total,uint32_t empty,uint32_t tier=0) {
    const uint32_t max=MaxQueries(performance,tier);
    if(total<32u) return max;
    if(uint64_t(empty)*8u<total) return max/4u;
    if(uint64_t(empty)*3u<total) return max/2u;
    return max;
}
}

#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
namespace dsr::hle::nvn::efg {
enum class Quality : int { Adaptive=0, Eco=1, Performance=2, Quality=3, Legacy=4 };
inline Quality Preset(int v) { return Quality(std::clamp(v,0,4)); }
inline int RequestedMultiplier(int v) { return std::clamp(v,2,4); }
inline int MinimumDivisor(Quality q) {
    switch(q) {
        case Quality::Eco:return 16;
        case Quality::Performance:return 12;
        default:return 8;
    }
}
inline int EffectiveDivisor(Quality q,int adaptive) {
    return std::max(MinimumDivisor(q),std::clamp(adaptive,8,16));
}
inline int64_t PeriodFor(int multiplier) {
    return 1'000'000'000ll/(30ll*RequestedMultiplier(multiplier));
}
inline bool RefreshSupports(int multiplier,int64_t refresh) {
    if(refresh<2'000'000||refresh>40'000'000)return false;
    const int64_t period=PeriodFor(multiplier);
    const int64_t n=std::max<int64_t>(1,(period+refresh/2)/refresh);
    return std::llabs(n*refresh-period)<=350'000;
}
// FIFO can pace a phase on every refresh, or on every Nth refresh when the
// output period is an integral multiple of the panel period. This matters on
// high-refresh panels when GOOGLE display timing is unavailable.
inline bool FifoRefreshSupports(int multiplier,int64_t refresh) {
    return RefreshSupports(multiplier,refresh);
}
struct Headroom {
    bool timed=false;
    int64_t refresh=0;
    uint32_t samples=0;
    double total_gpu_ms=0, resolve_ms=0, hud_ms=0;
};
// Admit higher multipliers only on a compatible measured refresh and with
// conservative projected GPU headroom. Hold hysteresis outside this function.
inline int AdmitMultiplier(int requested, Quality q, const Headroom& h) {
    requested=RequestedMultiplier(requested);
    if(requested==2||q==Quality::Legacy||h.samples<8||
       !std::isfinite(h.total_gpu_ms)||!std::isfinite(h.resolve_ms)||!std::isfinite(h.hud_ms)||
       h.total_gpu_ms<=0||h.resolve_ms<0||h.hud_ms<0)return 2;
    // Current aggregate can already include extra phases. Conservative
    // overestimation is preferable to oversubscribing the mobile GPU.
    for(int n=requested;n>=3;--n) {
        if(!(h.timed?RefreshSupports(n,h.refresh):FifoRefreshSupports(n,h.refresh)))continue;
        const double extra=std::max(0.75,h.resolve_ms+h.hud_ms);
        if(h.total_gpu_ms+(n-2)*extra<=27.0)return n;
    }
    return 2;
}
class MultiplierGate {
public:
    void Reset(){active_=candidate_=2;stable_=0;}
    int Update(int admitted) {
        admitted=RequestedMultiplier(admitted);
        if(admitted<active_) {active_=candidate_=admitted;stable_=0;return active_;}
        if(admitted==active_) {candidate_=active_;stable_=0;return active_;}
        if(candidate_!=admitted){candidate_=admitted;stable_=1;}
        else if(stable_<30)++stable_;
        if(stable_>=30){active_=candidate_;stable_=0;}
        return active_;
    }
    int Active()const{return active_;}
private:int active_=2,candidate_=2,stable_=0;
};
inline float Phase(int index,int multiplier) {
    const int n=RequestedMultiplier(multiplier);
    return float(std::clamp(index+1,1,n-1))/float(n);
}
} // namespace dsr::hle::nvn::efg

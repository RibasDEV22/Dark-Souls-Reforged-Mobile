#pragma once
#include <algorithm>
#include <cstdint>
namespace dsr::hle::nvn::efg {
using Ns=int64_t;
inline constexpr Ns kOutputPeriod=16'666'667;
inline constexpr Ns kLead=2'000'000;
inline constexpr Ns kMaxAge=20'000'000;
inline constexpr Ns kAcquireBudget=2'000'000;
struct Plan {
    bool accept=false;
    Ns desired=0;
};
inline bool Fresh(Ns now,Ns queued) {
    return queued>0 && now>=queued && now-queued<=kMaxAge;
}
// Match output cadence to integral display refresh multiples if available.
// If the panel is not compatible (e.g. fixed 90 Hz), don't pretend it is.
inline Ns OutputPeriod(Ns refresh) {
    if(refresh<2'000'000 || refresh>40'000'000) return kOutputPeriod;
    const Ns n=std::max<Ns>(1,(kOutputPeriod+refresh/2)/refresh);
    const Ns p=n*refresh;
    return p>=kOutputPeriod-500'000 && p<=kOutputPeriod+500'000 ? p:kOutputPeriod;
}
inline bool CompatibleRefresh(Ns refresh) {
    if(refresh<2'000'000 || refresh>40'000'000) return false;
    const Ns n=std::max<Ns>(1,(kOutputPeriod+refresh/2)/refresh);
    const Ns p=n*refresh;
    return p>=kOutputPeriod-500'000 && p<=kOutputPeriod+500'000;
}
// Recorder-only clock. A pair is scheduled only after the generated image
// has been successfully acquired. Reset on any dropped pair or swapchain
// change. Never delay a real image just to recover an already missed slot.
class Scheduler {
public:
    void Reset() { last_=0; first_=0; interval_=kOutputPeriod; }
    Plan Generated(Ns now,Ns queued,Ns refresh,bool timed) {
        first_=0;
        if(!Fresh(now,queued)) {Reset();return {};}
        interval_=OutputPeriod(refresh);
        if(!timed) return {true,0};
        Ns target=now+kLead;
        if(last_) {
            const Ns next=last_+interval_;
            // Keep phase on small jitter, but do not build an unbounded queue.
            if(next>now+interval_) {Reset();return {};}
            if(next>=now-kLead) target=std::max(target,next);
        }
        return {true,target};
    }
    void AcceptedGenerated(Ns desired) {first_=desired;}
    Ns Real(Ns now,bool paired,bool timed) {
        if(!timed || !paired || !first_) {Reset();return 0;}
        const Ns next=first_+interval_;
        first_=0;
        if(next<=now || next>now+2*interval_) {Reset();return 0;}
        return next;
    }
    void AcceptedReal(Ns desired) {last_=desired;first_=0;}
    Ns Interval() const {return interval_;}
private:
    Ns last_=0,first_=0,interval_=kOutputPeriod;
};
} // namespace dsr::hle::nvn::efg

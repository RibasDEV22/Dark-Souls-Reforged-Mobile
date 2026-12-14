#pragma once
#include <algorithm>
#include <cstdint>
#include "hle/nvn/enhanced_frame_generation/quality.h"
namespace dsr::hle::nvn::efg {
using Ns=int64_t;
inline constexpr Ns kOutputPeriod=16'666'667;
inline constexpr Ns kLead=2'000'000;
inline constexpr Ns kMaxAge=33'333'333;
inline constexpr Ns kAcquireBudget=2'000'000;
// Allow up to one output refresh for compositor backpressure, bounded.
inline Ns AcquireBudget(int multiplier) {
    return RequestedMultiplier(multiplier)==2 ? 16'000'000 : std::min<Ns>(PeriodFor(multiplier),10'000'000);
}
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
    void Reset() { last_=0; first_=0; interval_=kOutputPeriod; multiplier_=2; accepted_=0; }
    Plan Generated(Ns now,Ns queued,Ns refresh,bool timed,int multiplier=2,int index=0) {
        multiplier=RequestedMultiplier(multiplier);
        if(index<0||index>=multiplier-1||queued<=0||now<queued||
           now-queued>kMaxAge+Ns(index)*PeriodFor(multiplier)) {Reset();return {};}
        if(index>0) {
            // No later optional phase may survive a dropped earlier phase.
            if(multiplier!=multiplier_||index!=accepted_||
               !(timed?RefreshSupports(multiplier,refresh):FifoRefreshSupports(multiplier,refresh))) {Reset();return {};}
            if(!timed) return {true,0};
            if(!first_) {Reset();return {};}
            const Ns target=first_+interval_;
            if(target<now-kLead||target>now+Ns(index+1)*interval_) {Reset();return {};}
            return {true,std::max(now+kLead,target)};
        }
        first_=0;accepted_=0;multiplier_=multiplier;
        if(multiplier>2&&!(timed?RefreshSupports(multiplier,refresh):FifoRefreshSupports(multiplier,refresh))) {Reset();return {};}
        interval_=multiplier==2?OutputPeriod(refresh):PeriodFor(multiplier);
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
    void AcceptedGenerated(Ns desired) {first_=desired;++accepted_;}
    Ns Real(Ns now,bool paired,bool timed) {
        if(!timed || !paired || !first_ || accepted_!=multiplier_-1) {Reset();return 0;}
        const Ns next=first_+interval_;
        first_=0;
        if(next<=now || next>now+Ns(multiplier_)*interval_) {Reset();return 0;}
        return next;
    }
    void AcceptedReal(Ns desired) {last_=desired;first_=0;accepted_=0;}
    Ns Interval() const {return interval_;}
private:
    Ns last_=0,first_=0,interval_=kOutputPeriod;
    int multiplier_=2,accepted_=0;
};
// Recover the normal game cap after sustained zero delivery, then probe again.
class DeliveryGate {
public:
    void Reset(){*this={};}
    bool Update(bool eligible,uint64_t delivered) {
        if(!eligible){Reset();seen_=delivered;return false;}
        if(cooldown_>0) {seen_=delivered;--cooldown_;return false;}
        if(delivered!=seen_) {seen_=delivered;misses_=0;}
        else if(++misses_>=90) {misses_=0;cooldown_=180;return false;}
        return true;
    }
private:uint64_t seen_=0;int misses_=0,cooldown_=0;
};
} // namespace dsr::hle::nvn::efg

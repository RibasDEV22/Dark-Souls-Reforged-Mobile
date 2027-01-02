#pragma once
#include "hle/nvn/enhanced_temporal/profile.h"
namespace dsr::hle::nvn::efg {
using temporal::Stage;
using temporal::kStageCount;
using temporal::kQueryCount;
using temporal::TickDelta;
using temporal::Timings;
using temporal::Profile;
}

namespace dsr::hle::nvn::efg {
// Separate render-thread policy. Timings are fence-completed and sampled
// asynchronously; only a new sample may advance the EFG cost hysteresis.
class Budget {
public:
    void Reset(){*this={};}
    void Update(double cadence,double gpu,double efg_ms,bool fresh) {
        if(!std::isfinite(cadence)||cadence<=0||cadence>180) {Reset();return;}
        // Missing fence-completed samples do not erase expensive-sample streaks.
        if(fresh&&std::isfinite(efg_ms)&&efg_ms>=0) {
            cost_bad_=efg_ms>Limit()?std::min(cost_bad_+1,120):0;
            cost_fast_=efg_ms<Limit()*0.65;
            have_cost_=true;
        }
        const bool slow=cadence>42||gpu>31;
        // While suspended no interpolation timings arrive. Allow a bounded
        // low-resolution retry on a stable near-30fps GPU, rather than requiring
        // <25ms forever (which can lock FG off even after load has subsided).
        const bool retry=Suspended()&&cadence<37&&gpu>0&&gpu<30;
        const bool fast=retry||(!Suspended()&&cadence<37&&gpu>0&&gpu<25&&
            (!have_cost_||cost_fast_));
        bad_=slow?std::min(bad_+1,120):0;
        good_=fast?std::min(good_+1,120):0;
        if(bad_>=8||cost_bad_>=8) {
            if(level_<3)++level_;
            ClearCounters();
        } else if(good_>=45) {
            if(level_>0)--level_;
            ClearCounters();
        }
    }
    int Divisor() const {return level_==0?8:level_==1?12:16;}
    bool Suspended() const {return level_==3;}
    double Limit() const {return level_==0?5.0:level_==1?4.0:3.0;}
private:
    void ClearCounters(){bad_=good_=cost_bad_=0;have_cost_=false;cost_fast_=false;}
    int level_=0,bad_=0,good_=0,cost_bad_=0;
    bool have_cost_=false,cost_fast_=false;
};
} // namespace dsr::hle::nvn::efg

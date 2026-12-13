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
        const bool cost_bad=fresh&&efg_ms>Limit();
        const bool slow=cadence>42||gpu>31||cost_bad;
        const bool fast=cadence<37&&gpu>0&&gpu<25&&(!fresh||efg_ms<Limit()*0.65);
        bad_=slow?std::min(bad_+1,120):0;
        good_=fast?std::min(good_+1,120):0;
        if(bad_>=8) {
            if(level_<3)++level_;
            bad_=good_=0;
        } else if(good_>=45) {
            if(level_>0)--level_;
            bad_=good_=0;
        }
    }
    int Divisor() const {return level_==0?8:level_==1?12:16;}
    bool Suspended() const {return level_==3;}
    double Limit() const {return level_==0?5.0:level_==1?4.0:3.0;}
private:
    int level_=0,bad_=0,good_=0;
};
} // namespace dsr::hle::nvn::efg

#pragma once
#include "hle/nvn/enhanced_super_resolution/spatial_policy.h"
#include <cmath>
namespace dsr::hle::nvn::esr {
// RelaxedPrecision is only a permission for the driver to use less precision,
// not a request for Float16 capability. Auto protects >8-bit color formats.
constexpr bool PreferFull(int setting,bool eightBitColor){
    return setting==2||(setting!=1&&!eightBitColor);
}
class MobileBudget {
public:
    void Reset(){*this={};}
    uint32_t Effective(uint32_t cap,bool adaptive) const {
        return !adaptive||!initialized_?cap:std::min(cap,quality_);
    }
    // Called once per real guest Present, never per generated presentation.
    // Whole-GPU timing is a pressure signal, NOT a measurement of ESR cost.
    void Update(uint32_t cap,bool adaptive,double dt,double gpu,double target,bool severe,bool valid){
        cap=std::min(cap,4u);
        if(!adaptive||!cap){Reset();return;}
        if(!initialized_||cap!=cap_){
            Reset();initialized_=true;cap_=quality_=cap;
        }
        if(!valid||!std::isfinite(dt)||dt<=0||dt>0.25){
            bad_=good_=0;return;
        }
        if(severe){quality_=1;bad_=good_=0;cooldown_=1.0;return;}
        cooldown_=std::max(0.0,cooldown_-dt);
        if(!std::isfinite(gpu)||!std::isfinite(target)||gpu<=0||target<=0){
            bad_=good_=0;return;
        }
        if(cooldown_>0){bad_=good_=0;return;}
        const double load=gpu/target;
        if(load>0.96){bad_+=dt;good_=0;}
        else if(load<0.72){good_+=dt;bad_=0;}
        else {bad_=good_=0;}
        if(bad_>=0.8&&quality_>1){--quality_;bad_=good_=0;cooldown_=0.75;}
        else if(good_>=4.0&&quality_<cap_){++quality_;bad_=good_=0;cooldown_=1.0;}
    }
private:
    bool initialized_=false;
    uint32_t cap_=0,quality_=0;
    double bad_=0,good_=0,cooldown_=0;
};
}

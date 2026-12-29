#include "hle/nvn/enhanced_frame_generation/quality.h"
#include <cassert>
#include <cmath>
#include <cstdio>
using namespace dsr::hle::nvn::efg;
int main(){
    assert(EffectiveDivisor(Quality::Eco,8)==16);
    assert(EffectiveDivisor(Quality::Performance,8)==12);
    assert(EffectiveDivisor(Quality::Quality,16)==16);
    assert(RefreshSupports(4,8333333));
    assert(RefreshSupports(3,11111111));
    assert(!RefreshSupports(3,8333333));
    assert(!RefreshSupports(4,16666667));
    assert(!RefreshSupports(3,0));
    Headroom h{true,8333333,10,18,1.5,0.4};
    assert(AdmitMultiplier(4,Quality::Adaptive,h)==4);
    h.timed=false;
    assert(AdmitMultiplier(4,Quality::Adaptive,h)==4);
    assert(FifoRefreshSupports(2,8333333)); // 60 Hz output on a 120 Hz panel
    assert(FifoRefreshSupports(3,5555556)); // 90 Hz output on a 180 Hz panel
    assert(!FifoRefreshSupports(3,8333333)); // 90 Hz is not integral on 120 Hz
    assert(AdmitMultiplier(3,Quality::Adaptive,h)==2);
    h.timed=true;
    assert(AdmitMultiplier(3,Quality::Adaptive,h)==2);
    h.refresh=11111111;
    assert(AdmitMultiplier(4,Quality::Adaptive,h)==3);
    h.total_gpu_ms=29;
    assert(AdmitMultiplier(4,Quality::Adaptive,h)==2);
    h.total_gpu_ms=18;h.samples=0;
    assert(AdmitMultiplier(4,Quality::Adaptive,h)==2);
    h.samples=20;
    assert(AdmitMultiplier(4,Quality::Legacy,h)==2);
    MultiplierGate g;
    for(int i=0;i<29;i++)assert(g.Update(4)==2);
    assert(g.Update(4)==4);
    assert(g.Update(2)==2);
    g.Reset();
    assert(g.Active()==2);
    assert(std::fabs(Phase(0,3)-1.f/3.f)<1e-6f);
    assert(Phase(2,4)==0.75f);
    std::puts("Enhanced Frame Generation quality policy: PASS");
}

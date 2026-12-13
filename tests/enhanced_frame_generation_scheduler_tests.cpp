#include "hle/nvn/enhanced_frame_generation/scheduler.h"
#include <cassert>
#include <cstdio>
using namespace dsr::hle::nvn::efg;
int main() {
    constexpr Ns t=1'000'000'000;
    Scheduler s;
    assert(CompatibleRefresh(16'666'667));
    assert(CompatibleRefresh(8'333'333));
    assert(!CompatibleRefresh(11'111'111));
    assert(!CompatibleRefresh(0));
    assert(OutputPeriod(8'333'333)==16'666'666);
    assert(OutputPeriod(11'111'111)==kOutputPeriod);
    assert(!Fresh(t,t+1));
    assert(!Fresh(t,0));
    assert(!Fresh(t,t-kMaxAge-1));
    auto p=s.Generated(t,t-1'000'000,16'666'667,true);
    assert(p.accept&&p.desired==t+kLead);
    s.AcceptedGenerated(p.desired);
    auto real=s.Real(t+1'000'000,true,true);
    assert(real-p.desired==kOutputPeriod);
    s.AcceptedReal(real);
    p=s.Generated(t+33'333'334,t+32'000'000,16'666'667,true);
    assert(p.accept&&p.desired>=real+kOutputPeriod);
    s.AcceptedGenerated(p.desired);
    assert(s.Real(p.desired+2*kOutputPeriod,true,true)==0);
    p=s.Generated(t,t,0,false);
    assert(p.accept&&p.desired==0);
    s.AcceptedGenerated(0);
    assert(s.Real(t,true,false)==0);
    assert(!s.Generated(t,t-kMaxAge-1,0,true).accept);
    assert(s.Real(t,false,true)==0);
    p=s.Generated(t,t,0,true);
    s.AcceptedGenerated(p.desired);
    real=s.Real(t,true,true);
    s.AcceptedReal(real);
    assert(!s.Generated(t+1,t+1,0,true).accept);
    s.Reset();
    assert(s.Generated(t,t,0,true).accept);
    std::puts("Enhanced Frame Generation scheduler: PASS");
}

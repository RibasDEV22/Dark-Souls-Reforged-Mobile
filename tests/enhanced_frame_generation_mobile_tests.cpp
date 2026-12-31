#include "hle/nvn/enhanced_frame_generation/mobile_budget.h"
#include <cassert>
#include <cmath>
#include <cstdio>
using namespace dsr::hle::nvn::efg;
int main(){
    assert(TickDelta(250,5,8)==11);
    assert(TickDelta(UINT64_MAX-2,3,64)==6);
    assert(TickDelta(5,9,0)==0);
    Timings t{};t.ms={0.5,1.0,1.5,0.25,0.25};
    Profile p;p.Add(t);assert(p.samples==1&&std::fabs(p.mean-3.5)<1e-9);
    t.ms[1]=2;p.Add(t);assert(p.samples==2&&p.mean>3.5&&p.peak>=4.5);
    p.Reset();assert(p.samples==0);
    Budget b;
    for(int i=0;i<7;++i)b.Update(33,20,6,true);
    assert(b.Divisor()==8);
    b.Update(33,20,6,true);assert(b.Divisor()==12);
    for(int i=0;i<8;++i)b.Update(43,32,0,false);
    assert(b.Divisor()==16&&!b.Suspended());
    for(int i=0;i<8;++i)b.Update(43,32,0,false);
    assert(b.Suspended());
    for(int i=0;i<44;++i)b.Update(33,28,0,false);
    assert(b.Suspended());
    b.Update(33,28,0,false);
    assert(!b.Suspended()&&b.Divisor()==16);
    for(int i=0;i<90;++i)b.Update(33,20,1,true);
    assert(b.Divisor()==8);
    b.Update(190,20,0,false);assert(b.Divisor()==8);
    b.Reset();
    for(int i=0;i<7;++i){b.Update(33,20,6,true);b.Update(33,20,0,false);}
    assert(b.Divisor()==8);
    b.Update(33,20,6,true);assert(b.Divisor()==12);
    p.Reset();t.ms={-1,2,1,0,0};p.Add(t);assert(p.samples==0);
    std::puts("Enhanced Frame Generation mobile policy: PASS");
}

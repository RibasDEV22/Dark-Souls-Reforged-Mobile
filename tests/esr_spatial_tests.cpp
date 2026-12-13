#include "hle/nvn/enhanced_super_resolution/spatial_policy.h"
#include "hle/nvn/enhanced_super_resolution/spatial_math.h"
#include "hle/nvn/enhanced_super_resolution/mobile_policy.h"
#include <cassert>
#include <cstdio>
using namespace dsr::hle::nvn::esr;
int main(){
    static_assert(Quality(-1)==0&&Quality(9)==4);
    static_assert(Sharpness(-1)==0.f&&Sharpness(100)==1.f);
    static_assert(MaxColorReads(1)==5&&MaxColorReads(4)==13);
    static_assert(MaxDepthReads(2)==0&&MaxDepthReads(4)==4);
    static_assert(MaxColorReads(2)==9&&MaxColorReads(3)==13);
    static_assert(AAStrength(-1)==0.f&&AAStrength(100)==1.f);
    assert(Extent(640,360,1280,720));assert(Extent(854,480,1280,720));
    assert(Extent(1280,720,1280,720));assert(!Extent(1280,720,640,360));
    assert(!Extent(640,360,1280,1080));assert(!Extent(0,0,1280,720));
    assert(!Extent(320,180,1280,720));assert(!Extent(4096,4096,4096,4096));
    assert(SourcePosition(0.5,640,1280)==0);
    assert(SourcePosition(1279.5,640,1280)==639);
    assert(SourcePosition(15.5,640,640)==15);
    const auto near=[](double a,double b){return std::abs(a-b)<1e-10;};
    for(int a=0;a<=4;++a)for(int b=0;b<=4;++b)
    for(int c=0;c<=4;++c)for(int d=0;d<=4;++d){
        double previous=b;
        for(int k=0;k<=32;++k){
            const double t=k/32.0,v=Cubic(a,b,c,d,t);
            assert(v>=std::min(b,c)&&v<=std::max(b,c));
            assert(b<=c?v+1e-10>=previous:v-1e-10<=previous);
            previous=v;
            assert(near(Triangle(a,b,c,d,t,0,true),Triangle(a,b,c,d,t,0,false)));
            assert(near(Triangle(a,b,c,d,t,1,true),Triangle(a,b,c,d,t,1,false)));
            assert(near(Triangle(a,b,c,d,0,t,true),Triangle(a,b,c,d,0,t,false)));
            assert(near(Triangle(a,b,c,d,1,t,true),Triangle(a,b,c,d,1,t,false)));
            assert(near(Triangle(1,1,1,1,t,1-t,true),1));
            assert(near(Triangle(1,1,1,1,t,1-t,false),1));
        }
        assert(near(previous,c));
    }
    assert(OrthogonalFade(0)==0&&OrthogonalFade(1)==0&&OrthogonalFade(0.5)==1);
    static_assert(!PreferFull(0,true)&&PreferFull(0,false));
    static_assert(!PreferFull(1,false)&&PreferFull(2,true));
    MobileBudget budget;
    assert(budget.Effective(4,true)==4);
    for(int k=0;k<10;++k)budget.Update(4,true,0.1,19,16.67,false,true);
    assert(budget.Effective(4,true)==3);
    for(int k=0;k<50;++k)budget.Update(4,true,0.1,9,16.67,false,true);
    assert(budget.Effective(4,true)==4);
    budget.Update(4,true,0.1,30,16.67,true,true);
    assert(budget.Effective(4,true)==1&&budget.Effective(4,false)==4);
    for(int k=0;k<100;++k)budget.Update(4,true,0.1,0,16.67,false,true);
    assert(budget.Effective(4,true)==1);
    budget.Update(2,true,0.1,9,16.67,false,true);
    assert(budget.Effective(2,true)==2);
    budget.Reset();assert(budget.Effective(4,true)==4);
    std::puts("ESR spatial policy, mobile budget and scalar reconstruction: PASS");
}

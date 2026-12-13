#include "hle/nvn/enhanced_super_resolution/spatial_policy.h"
#include <cassert>
#include <cstdio>
using namespace dsr::hle::nvn::esr;
int main(){
    static_assert(Quality(-1)==0&&Quality(9)==4);
    static_assert(Sharpness(-1)==0.f&&Sharpness(100)==1.f);
    static_assert(MaxColorReads(1)==5&&MaxColorReads(4)==13);
    static_assert(MaxDepthReads(2)==0&&MaxDepthReads(4)==5);
    assert(Extent(640,360,1280,720));assert(Extent(854,480,1280,720));
    assert(Extent(1280,720,1280,720));assert(!Extent(1280,720,640,360));
    assert(!Extent(640,360,1280,1080));assert(!Extent(0,0,1280,720));
    assert(!Extent(320,180,1280,720));assert(!Extent(4096,4096,4096,4096));
    std::puts("ESR spatial policy: PASS");
}

#include "hle/nvn/enhanced_super_resolution/capture.h"
#include <cassert>
#include <cstdio>
using namespace dsr::hle::nvn;
int main(){
    esr::Capture c;temporal::Frame f{};
    f.id=10;f.width=640;f.height=360;f.format=37;f.clean_hud=true;
    f.time=temporal::Clock::time_point{}+std::chrono::seconds(1);
    assert(esr::EligibleExtent(640,360));assert(!esr::EligibleExtent(4096,4096));
    assert(!c.Begin(f,10,true).valid());assert(c.Next()==0&&c.Depth());
    assert(c.Finish(10,10,true)&&c.Previous()==0);
    ++f.id;f.time+=std::chrono::milliseconds(33);
    assert(c.Begin(f,11,false).valid());assert(c.Next()==1&&!c.Depth());
    assert(c.Products().PublishLuma(c.Products().NextLuma()));
    assert(c.Products().PublishFlow(true));assert(!c.Finish(11,12,true));
    assert(c.Previous()==-1);
    ++f.id;f.time+=std::chrono::milliseconds(33);
    assert(!c.Begin(f,12,true).valid());assert(!c.Finish(13,12,true));
    assert(!c.Pending());assert(!c.Begin(f,12,true).valid());
    assert(!c.Begin(f,13,true).valid());assert(!c.Pending());
    std::puts("ESR capture: PASS");
}

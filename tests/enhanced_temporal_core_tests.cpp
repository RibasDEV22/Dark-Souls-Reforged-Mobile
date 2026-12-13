#include "hle/nvn/enhanced_temporal/core.h"
#include <cassert>
#include <cstdio>
using namespace dsr::hle::nvn::temporal;
int main(){
    Core c;Frame f{};
    f.id=10;f.width=1280;f.height=720;f.format=37;f.clean_hud=true;
    f.time=Clock::time_point{}+std::chrono::seconds(1);
    assert(!c.Begin(f).valid());
    assert(!c.PublishLuma(0));c.Finish(true);
    auto advance=[&]{++f.id;f.time+=std::chrono::milliseconds(33);};
    advance();assert(c.Begin(f).valid());assert(c.PreviousLuma()==-1);
    assert(!c.PublishFlow(true));assert(!c.PublishScene());
    assert(c.NextLuma()==0&&c.PublishLuma(0));assert(!c.PublishLuma(1));
    assert(c.PublishFlow(true)&&c.Has(Product::Reverse));assert(c.PublishScene());
    c.Finish(true);assert(!c.Has(Product::Forward));
    advance();assert(c.Begin(f).valid());assert(c.PreviousLuma()==0&&c.NextLuma()==1);
    assert(!c.PublishLuma(0));assert(c.PublishLuma(1));
    assert(c.PublishFlow(false)&&!c.Has(Product::Reverse));
    c.InvalidateFlow();assert(!c.Has(Product::Forward)&&c.Has(Product::Luma));
    c.Finish(true);advance();assert(c.Begin(f).valid());assert(c.PreviousLuma()==1);
    const auto epoch=c.Epoch();c.Finish(false);assert(c.Epoch()!=epoch);
    advance();assert(!c.Begin(f).valid());c.Finish(true);
    advance();assert(c.Begin(f).valid());assert(c.PreviousLuma()==-1);
    assert(c.PublishLuma(0));c.Finish(true);
    advance();f.clean_hud=false;assert(c.Begin(f).reject==Reject::Geometry);
    assert(c.PreviousLuma()==-1);c.Finish(true);
    advance();assert(c.Begin(f).valid());assert(c.PreviousLuma()==-1);
    advance();assert(!c.Begin(f).valid());c.Finish(true);
    advance();assert(c.Begin(f).valid());c.Finish(true);
    advance();assert(c.Begin(f).valid());assert(c.PreviousLuma()==-1);
    c.Reset();assert(!c.Has(Product::Luma));
    std::puts("Enhanced Temporal Core: PASS");
}

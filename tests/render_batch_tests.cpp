#include "hle/nvn/render_batch_policy.h"
#include "hle/nvn/enhanced_occlusion/policy.h"
#include <cassert>
#include <cstdio>
using namespace dsr::hle::nvn::render_batch;
int main() {
    for (uint32_t mask = 0; mask < 65536; ++mask) {
        uint32_t seen=0, calls=0, end=0;
        ForBindingRuns(mask,[&](uint32_t first,uint32_t count) {
            assert(count && first+count<=16);
            assert(calls==0 || first>end);
            const uint32_t run=((1u<<count)-1u)<<first;
            assert(!(seen&run)); seen|=run; end=first+count; ++calls;
        });
        assert(seen==mask);
        assert(calls==uint32_t(__builtin_popcount(mask & ~(mask<<1))));
    }
    uint64_t views[9]={1,2,3,4,5,6,7,8,9};
    auto a=MakeFramebufferKey(15,1280,720,views,9);
    assert(a==MakeFramebufferKey(15,1280,720,views,9));
    assert(a!=MakeFramebufferKey(16,1280,720,views,9));
    assert(a!=MakeFramebufferKey(15,720,1280,views,9));
    assert(a!=MakeFramebufferKey(15,1280,720,views,8));
    for(uint64_t v:views) assert(UsesView(a,v));
    assert(!UsesView(a,0)); assert(!UsesView(a,15));
    views[8]=10;
    assert(a!=MakeFramebufferKey(15,1280,720,views,9));
    auto b=MakeFramebufferKey(15,1280,720,views,1);
    assert(UsesView(b,1) && !UsesView(b,2));
    std::puts("Vulkan batching and framebuffer keys: PASS (65536 masks)");
    namespace eo=dsr::hle::nvn::enhanced_occlusion;
    using A=eo::Action;
    eo::History h{};
    for(uint32_t f=1;f<=3;++f){
        assert(eo::Decide(h,f,false,true)==A::Probe);
        eo::Submitted(h,f);eo::Observe(h,f,f,true,false);
    }
    assert(eo::Decide(h,4,false,true)==A::Skip);
    assert(eo::Decide(h,4,false,true)==A::Draw);
    assert(eo::Decide(h,5,false,true)==A::Probe);
    eo::Submitted(h,5);
    assert(eo::Decide(h,6,false,true)==A::Draw);
    eo::Observe(h,5,6,false,false);
    assert(!h.ready && !h.zeros);
    assert(eo::Decide(h,7,false,false)==A::Draw);
    assert(eo::Decide(h,9,true,true)==A::Probe);
    eo::Submitted(h,9);eo::Observe(h,8,9,true,false);assert(h.pending);
    eo::Observe(h,9,9,true,true);
    assert(eo::Decide(h,10,true,true)==A::Draw);
    assert(eo::QueryBudget(true,100,0)==2);
    assert(eo::QueryBudget(false,100,80)==4);
    assert(eo::QueryBudget(false,100,0)==1);
    assert(eo::MaxQueries(true)==8 && eo::MaxQueries(false)==4);
    assert(eo::AttemptLimit(true)==48 && eo::AttemptLimit(false)==24);
    assert(eo::ByteLimit(true)==256u*1024 && eo::ByteLimit(false)==128u*1024);
    assert(eo::TimeLimitNs(true)==180000 && eo::TimeLimitNs(false)==100000);
    assert(eo::PoorYield(64,0,0));
    assert(eo::PoorYield(64,32,3));
    assert(!eo::PoorYield(64,32,16));
    assert(!eo::PoorYield(8,2,0));
    std::puts("Enhanced Occlusion temporal policy: PASS");
}

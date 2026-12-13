#include "hle/nvn/render_batch_policy.h"
#include "hle/nvn/enhanced_occlusion/policy.h"
#include "hle/nvn/enhanced_occlusion/hiz_reference.h"
#include "hle/nvn/enhanced_occlusion/spatial_reference.h"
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
    assert(eo::RetryPause(0)==60 && eo::RetryPause(1)==120 && eo::RetryPause(2)==300);
    assert(eo::ColdAllowed(3,4,0) && !eo::ColdAllowed(4,4,0));
    assert(eo::ColdAllowed(1,4,20) && !eo::ColdAllowed(2,4,20));
    assert(eo::ColdAllowed(0,1,20) && !eo::ColdAllowed(1,1,20));
    assert(eo::VisibleCooldown(h,10) && !eo::VisibleCooldown(h,41));
    eo::History hot{};
    assert(eo::Decide(hot,1,true,true)==A::Probe);
    eo::Submitted(hot,1);
    assert(eo::HotCandidate(hot,2) && !eo::HotCandidate(hot,3));
    eo::Observe(hot,1,2,true,false);
    assert(eo::HotCandidate(hot,2));
    assert(eo::Decide(hot,2,true,true)==A::Probe); // priority does not itself authorize skip
    eo::Submitted(hot,2);eo::Observe(hot,2,2,true,true);
    assert(!eo::HotCandidate(hot,3) && eo::VisibleCooldown(hot,3));
        eo::HistoryCache<4,4> table; // force all keys into one bucket
    for(uint64_t key=0;key<4;++key) {
        auto* e=table.FindOrInsert(key,1);
        assert(e && eo::Decide(*e,1,true,true)==A::Probe);
        eo::Submitted(*e,1);
    }
    assert(table.Size()==4 && !table.FindOrInsert(4,2));
    assert(table.Find(0) && table.Find(3));
    auto* replacement=table.FindOrInsert(4,42);
    assert(replacement && !replacement->seen && !replacement->pending);
    assert(!table.Find(0) && table.Find(4) && table.Size()==4);
    eo::Observe(*replacement,1,42,true,false);
    assert(!replacement->ready); // old GPU result cannot seed a replacement
    table.Clear();
    assert(table.Size()==0 && !table.Find(4));
    assert(table.FindOrInsert(0,43) && table.Size()==1);
    eo::HistoryCache<4,4> wrap;
    for(uint64_t key=0;key<4;++key) {
        auto* e=wrap.FindOrInsert(key,UINT32_MAX-2u);
        assert(e && eo::Decide(*e,UINT32_MAX-2u,true,true)==A::Probe);
    }
    assert(!wrap.FindOrInsert(5,2));
    assert(wrap.FindOrInsert(5,50));
    eo::RangeMemo<1> memo; // forced collision
    uint64_t hash=42;
    assert(!memo.Find(0x1000,64,1,&hash));
    memo.Put(0x1000,64,1,0); // zero is a valid hash
    assert(memo.Find(0x1000,64,1,&hash) && hash==0);
    assert(!memo.Find(0x1000,64,2,&hash));
    assert(!memo.Find(0x1000,32,1,&hash));
    memo.Put(0x2000,64,1,123);
    assert(!memo.Find(0x1000,64,1,&hash));
    assert(memo.Find(0x2000,64,1,&hash) && hash==123);
    assert(eo::MaxQueries(false,2)==8 && eo::MaxQueries(true,2)==16);
    assert(eo::MaxQueries(true,99)==16);
    assert(eo::QueryBudget(true,100,80,2)==16);
    assert(eo::QueryBudget(true,100,0,2)==4);
    assert(eo::RouteLimit(false)==256 && eo::RouteLimit(true)==512);
    assert(eo::CanExpand(true,60,20,16,32768,5400000));
    assert(!eo::CanExpand(true,60,20,16,32768,5400001));
    assert(!eo::CanExpand(true,60,20,12,32768,1000));
    assert(!eo::CanExpand(true,60,20,16,32767,1000));
    assert(!eo::CanExpand(true,59,20,16,32768,1000));
    for(uint64_t tag=0;tag<64;++tag) {
        unsigned small=0,medium=0,large=0;
        for(uint32_t f=0;f<4;++f) {
            small+=eo::DiscoveryEligible(tag,f,384);
            medium+=eo::DiscoveryEligible(tag,f,2048);
            large+=eo::DiscoveryEligible(tag,f,4096);
        }
        assert(small==1 && medium==2 && large==4);
    }
    uint16_t i16[]={6,2,7,3};
    uint32_t i32[]={60000,90000,10,42000};
    uint32_t lo=0,hi=0;
    assert(eo::ScanIndices<uint16_t>(reinterpret_cast<const uint8_t*>(i16),4,&lo,&hi)&&lo==2&&hi==7);
    assert(eo::ScanIndices<uint32_t>(reinterpret_cast<const uint8_t*>(i32),4,&lo,&hi)&&lo==10&&hi==90000);
    i16[2]=UINT16_MAX;i32[2]=UINT32_MAX;
    assert(!eo::ScanIndices<uint16_t>(reinterpret_cast<const uint8_t*>(i16),4,&lo,&hi));
    assert(!eo::ScanIndices<uint32_t>(reinterpret_cast<const uint8_t*>(i32),4,&lo,&hi));
    assert(!eo::ScanIndices<uint16_t>(reinterpret_cast<const uint8_t*>(i16),0,&lo,&hi));
    eo::History feedback{};
    eo::Submitted(feedback,2);
    assert(!eo::Observe(feedback,1,2,true,false)&&feedback.pending);
    assert(!eo::Observe(feedback,2,7,true,false)&&!feedback.ready);
    eo::Submitted(feedback,8);
    assert(eo::Observe(feedback,8,9,true,false)&&feedback.zeros==1);
    assert(!eo::Observe(feedback,8,9,true,false)&&feedback.zeros==1);
        assert(eo::ValidConstantMask((1u<<1)|(1u<<3),3));
    assert(!eo::ValidConstantMask(1u<<1,3));
    assert(!eo::ValidConstantMask((1u<<2)|(1u<<3),3));
    assert(!eo::ValidConstantMask((1u<<18)|(1u<<3),3));
    assert(eo::FitsBudget(8,8,16)&&!eo::FitsBudget(17,0,16)&&!eo::FitsBudget(8,9,16));
    assert(eo::IndexFallbackLimit(false)==16384 && eo::IndexFallbackLimit(true)==32768);
    using D=eo::DepthDirection;
    eo::DepthLevel z{3,3,{.1f,.2f,.3f,.4f,.5f,.6f,.7f,.8f,.9f}};
    auto reduced=eo::ReduceDepth(z,D::Less);
    assert(reduced.width==2&&reduced.height==2);
    assert(reduced.values[0]==.5f&&reduced.values[1]==.6f&&reduced.values[2]==.8f&&reduced.values[3]==.9f);
    assert(eo::ReduceDepth(reduced,D::Less).values[0]==.9f);
    assert(eo::RectangleOccluded(reduced,D::Less,0,0,1,1,.6f,.01f));
    assert(!eo::RectangleOccluded(reduced,D::Less,0,0,2,2,.6f,.01f));
    assert(!eo::RectangleOccluded(reduced,D::Less,0,0,1,1,.5f,0));
    auto rev=eo::ReduceDepth(z,D::Greater);
    assert(rev.values[0]==.1f&&rev.values[3]==.9f);
    assert(eo::RectangleOccluded(rev,D::Greater,1,1,2,2,.8f,.01f));
    assert(!eo::RectangleOccluded(rev,D::Greater,0,0,2,2,.8f,.01f));
    z.values[0]=std::numeric_limits<float>::quiet_NaN();
    assert(eo::ReduceDepth(z,D::Less).values[0]==1.f);
    assert(eo::ReduceDepth(z,D::Greater).values[0]==0.f);
    assert(!eo::RectangleOccluded(reduced,D::Less,0,0,3,3,.99f,0));
    assert(!eo::RectangleOccluded(reduced,D::Less,0,0,1,1,.99f,-.1f));
    assert(eo::DiscoveryPressure(6,true)==6 && eo::DiscoveryPressure(0,false)==0);
    assert(eo::DiscoveryPressure(5,true)==6 && eo::DiscoveryPressure(6,false)==5);
    for(uint64_t tag=0;tag<32;++tag) {
        unsigned count=0;
        for(uint32_t f=0;f<16;++f) count+=eo::DiscoveryEligible(tag,f,4096,6);
        assert(count==4);
    }
    assert(eo::VertexFallbackLimit(false)==8192 && eo::VertexFallbackLimit(true)==16384);
    eo::HistoryCache<1,1> unprobed;
    auto* u=unprobed.FindOrInsert(1,1);
    assert(u && eo::Decide(*u,1,false,false)==A::Draw);
    assert(!unprobed.FindOrInsert(2,9));
    assert(unprobed.FindOrInsert(2,10));
    std::array<eo::ClipCorner,8> corners{};
    for(unsigned i=0;i<8;++i) corners[i]={i&1?.5:-.5,i&2?.5:-.5,i&4?.75:.25,1};
    eo::ScreenBounds sb{};
    assert(eo::ProjectBounds(corners,false,&sb)==eo::BoundsClass::Projected);
    assert(sb.x0==.25 && sb.x1==.75 && sb.near_z==.25);
    assert(eo::ProjectBounds(corners,true,&sb)==eo::BoundsClass::Projected && sb.near_z==.75);
    corners[0].z=-.1;
    assert(eo::ProjectBounds(corners,false,&sb)==eo::BoundsClass::Unknown);
    for(auto& c:corners)c.x=2;
    assert(eo::ProjectBounds(corners,false,&sb)==eo::BoundsClass::Outside);
    corners[0].x=std::numeric_limits<double>::quiet_NaN();
    assert(eo::ProjectBounds(corners,false,&sb)==eo::BoundsClass::Unknown);
    assert(eo::PoorYieldWeighted(64,32,4,65535));
    assert(!eo::PoorYieldWeighted(64,32,4,65536));
    assert(eo::PoorYieldWeighted(64,32,0,0));
    assert(eo::RouteTimeLimitNs(false)==40000 && eo::RouteTimeLimitNs(true)==80000);
    assert(eo::NextChurn(2,1,true)==3 && eo::ChurnCooldown(3)==4);
    assert(eo::NextChurn(6,4,true)==6 && eo::ChurnCooldown(6)==8);
    assert(eo::NextChurn(5,9,true)==0 && eo::NextChurn(3,1,false)==2);
    float tail[]={.1f,.9f,.1f,.5f,.2f,.9f,.3f,.8f,.4f,.7f};
    assert(eo::ValidatePyramidTail(tail,4));
    assert(!eo::ValidatePyramidTail(tail,0) && !eo::ValidatePyramidTail(tail,5));
    tail[0]=.2f;assert(!eo::ValidatePyramidTail(tail,4));
    tail[0]=.1f;tail[9]=std::numeric_limits<float>::quiet_NaN();
    assert(!eo::ValidatePyramidTail(tail,4));
    tail[9]=.7f;tail[3]=.01f;assert(!eo::ValidatePyramidTail(tail,4));
    float one[]={.2f,.7f,.2f,.7f};assert(eo::ValidatePyramidTail(one,1));
    const uint32_t widths[]={1,2,3},heights[]={1,1,2};
    float chain[]={.1f,.9f, .1f,.8f,.5f,.9f,
                   .1f,.3f,.2f,.4f,.5f,.7f,.3f,.6f,.4f,.8f,.6f,.9f};
    assert(eo::ValidatePyramidLevels(chain,9,widths,heights,3));
    chain[5]=.8f;assert(!eo::ValidatePyramidLevels(chain,9,widths,heights,3));
    chain[5]=.9f;assert(!eo::ValidatePyramidLevels(chain,8,widths,heights,3));
    chain[17]=std::numeric_limits<float>::quiet_NaN();
    assert(!eo::ValidatePyramidLevels(chain,9,widths,heights,3));
    float positions[]={-1.f,2.f,3.f,99.f,4.f,-5.f,6.f,99.f,0.f,1.f,-7.f,99.f};
    eo::RawBounds raw{};
    assert(eo::ScanPositionBounds(reinterpret_cast<const uint8_t*>(positions),44,16,3,&raw));
    assert(raw.min[0]==-1.f && raw.min[1]==-5.f && raw.min[2]==-7.f);
    assert(raw.max[0]==4.f && raw.max[1]==2.f && raw.max[2]==6.f);
    assert(!eo::ScanPositionBounds(reinterpret_cast<const uint8_t*>(positions),43,16,3,&raw));
    positions[4]=std::numeric_limits<float>::infinity();
    assert(!eo::ScanPositionBounds(reinterpret_cast<const uint8_t*>(positions),44,16,3,&raw));
    assert(eo::CpuHeavyNoYield(false,60,0,0,600000,600000));
    assert(!eo::CpuHeavyNoYield(false,60,0,0,600000,599999));
    assert(!eo::CpuHeavyNoYield(true,60,0,0,600000,600000));
    assert(!eo::CpuHeavyNoYield(false,60,4,0,2000000,0));
    assert(!eo::CpuHeavyNoYield(false,60,1,8192,2000000,0));
    assert(!eo::CpuHeavyNoYield(false,59,0,0,2000000,0));
    eo::DepthLevel odd{5,3,std::vector<float>(15,.25f)};
    std::vector<eo::DepthLevel> pyramid{odd};
    for(unsigned i=0;i<3;++i) pyramid.push_back(eo::ReduceDepth(pyramid.back(),D::Less));
    assert(eo::PyramidRectangleOccluded(pyramid,D::Less,0,0,5,3,.5f,.01f));
    assert(!eo::PyramidRectangleOccluded(pyramid,D::Less,0,0,6,3,.5f,.01f));
    assert(!eo::PyramidRectangleOccluded(pyramid,D::Less,0,0,5,3,.25f,0));
    assert(!eo::PyramidRectangleOccluded({odd},D::Less,0,0,5,3,.5f,0));
    odd.values[14]=1.f;
    pyramid={odd};for(unsigned i=0;i<3;++i) pyramid.push_back(eo::ReduceDepth(pyramid.back(),D::Less));
    assert(!eo::PyramidRectangleOccluded(pyramid,D::Less,0,0,5,3,.5f,0));
    assert(eo::PyramidRectangleOccluded(pyramid,D::Less,0,0,2,2,.5f,0));
    pyramid[1].width=2;
    assert(!eo::PyramidRectangleOccluded(pyramid,D::Less,0,0,5,3,.5f,0));
    odd.values.assign(15,.75f);
    pyramid={odd};for(unsigned i=0;i<3;++i) pyramid.push_back(eo::ReduceDepth(pyramid.back(),D::Greater));
    assert(eo::PyramidRectangleOccluded(pyramid,D::Greater,0,0,5,3,.5f,.01f));
    assert(!eo::PyramidRectangleOccluded(pyramid,D::Greater,0,0,5,3,.75f,0));
    eo::MobilePressure mobile;
    for(int i=0;i<7;++i)mobile.Update(false,true,false);
    assert(mobile.tier==0);
    mobile.Update(false,true,false);assert(mobile.tier==1);
    mobile.Update(true,false,false);assert(mobile.tier==2);
    for(int i=0;i<59;++i)mobile.Update(false,false,true);
    assert(mobile.tier==2);
    mobile.Update(false,false,true);assert(mobile.tier==1);
    assert(eo::ColdCap(24,0,true)==24 && eo::ColdCap(24,1,true)==8);
    assert(eo::ColdCap(24,1,false)==12 && eo::ColdCap(24,2,false)==6);
    assert(eo::ColdCap(1,2,true)==1 && eo::ColdCap(0,2,true)==0);
    assert(eo::DiscoveryCost(1024,256,0)==4096 && eo::DiscoveryCost(1024,12,1)==2048);
    assert(eo::DiscoveryCost(UINT32_MAX,256,0)==UINT32_MAX);
    assert(eo::StableRoute(2,1,true)==3 && eo::StableRoute(8,1,true)==8);
    assert(eo::StableRoute(8,5,true)==0 && eo::StableRoute(8,1,false)==0);
    assert(eo::StableDiscovery(3,0,2) && !eo::StableDiscovery(3,0,3));
    eo::RawBounds aabb{{-.5f,-.5f,.25f},{.5f,.5f,.75f}},other{{.2f,-.8f,.1f},{.9f,.1f,.8f}},merged{};
    const std::array<double,16> identity{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    assert(eo::TransformBounds(aabb,identity,false,&sb)==eo::BoundsClass::Projected && sb.near_z==.25);
    assert(eo::MergeBounds(aabb,other,&merged) && merged.min[1]==-.8f && merged.max[0]==.9f);
    auto invalid=identity;invalid[0]=std::numeric_limits<double>::infinity();
    assert(eo::TransformBounds(aabb,invalid,false,&sb)==eo::BoundsClass::Unknown);
    other.min[0]=2.f;assert(!eo::MergeBounds(aabb,other,&merged));
    eo::BoundsTree<4> tree;
    eo::RawBounds boxes[]={
        {{-.5f,-.5f,.25f},{-.2f,.5f,.75f}},
        {{.2f,-.5f,.25f},{.5f,.5f,.75f}},
        {{2.f,0.f,.25f},{3.f,.5f,.75f}}
    };
    assert(tree.Build(boxes,3) && tree.Size()==5);
    uint32_t visited=0;
    assert(tree.Visit(identity,false,[](const eo::ScreenBounds&){return false;},
        [&](uint32_t i){visited|=1u<<i;}));
    assert(visited==3u);
    visited=0;
    assert(tree.Visit(invalid,false,[](const eo::ScreenBounds&){assert(false);return false;},
        [&](uint32_t i){visited|=1u<<i;}));
    assert(visited==7u); // unknown projection must fail open
    visited=0;
    assert(tree.Visit(identity,false,[](const eo::ScreenBounds&){return true;},
        [&](uint32_t i){visited|=1u<<i;}));
    assert(!visited); // verified occlusion callback rejects the parent
    boxes[0].min[0]=2.f;assert(!tree.Build(boxes,3) && !tree.Size());
    assert(!tree.Visit(identity,false,[](const eo::ScreenBounds&){return false;},[](uint32_t){}));
    eo::ScreenBounds old_screen{.1,.2,.4,.5,.7},new_screen{.3,.1,.8,.6,.4},swept{};
    assert(eo::SweptScreenBounds(old_screen,new_screen,false,&swept) && swept.x0==.1 &&
        swept.y0==.1 && swept.x1==.8 && swept.near_z==.4);
    assert(eo::SweptScreenBounds(old_screen,new_screen,true,&swept) && swept.near_z==.7);
    new_screen.x0=-1;assert(!eo::SweptScreenBounds(old_screen,new_screen,false,&swept));
    assert(eo::QueryAdmitted(0,0,4,1,4,false));
    assert(!eo::QueryAdmitted(1,0,4,1,4,false));
    assert(eo::QueryAdmitted(1,0,4,1,4,true));
    assert(!eo::QueryAdmitted(4,3,4,4,0,true));
    assert(!eo::QueryAdmitted(1,2,4,4,0,true));
    assert(!eo::QueryAdmitted(2,0,4,4,4,false));
    assert(eo::QueryAdmitted(2,1,4,4,4,false));
    eo::History pending{};
    eo::Decide(pending,10,true,true);eo::Submitted(pending,10);
    assert(eo::FreshPending(pending,14) && !eo::FreshPending(pending,15));
    pending.last_seen=14;
    assert(!eo::HotCandidate(pending,15));
    pending.last_probe=UINT32_MAX-1u;
    assert(eo::FreshPending(pending,2u) && !eo::FreshPending(pending,3u));
    assert(eo::AuditAdmitted(0,0,32) && eo::AuditAdmitted(1,29,32));
    assert(!eo::AuditAdmitted(2,0,32) && !eo::AuditAdmitted(0,30,32));
    assert(!eo::AuditAdmitted(0,0,2));
    assert(eo::ClassifyAudit(false,99)==eo::AuditResult::Unavailable);
    assert(eo::ClassifyAudit(true,0)==eo::AuditResult::Hidden);
    assert(eo::ClassifyAudit(true,1)==eo::AuditResult::Visible);
    // Worst supported BVH capacity: visit every leaf with unknown projection.
    static eo::BoundsTree<4096> large_tree;
    static std::array<eo::RawBounds,4096> large_boxes;
    large_boxes.fill(aabb);
    assert(large_tree.Build(large_boxes.data(),uint32_t(large_boxes.size())));
    assert(large_tree.Size()==8191u);
    uint32_t large_visited=0;
    assert(large_tree.Visit(invalid,false,[](const eo::ScreenBounds&){return false;},
        [&](uint32_t){++large_visited;}));
    assert(large_visited==4096u);
    eo::AuditProtection<2> protect;
    assert(!protect.Contains(1,2,10));
    assert(protect.Protect(1,2,10) && protect.Contains(1,2,10));
    assert(!protect.Contains(2,1,10));
    assert(protect.Protect(3,4,11) && !protect.Protect(5,6,12));
    assert(protect.Contains(1,2,609) && !protect.Contains(1,2,610));
    assert(protect.Protect(5,6,610) && protect.Contains(5,6,610));
    protect.Expire(1210);assert(!protect.Active(1210));
    assert(protect.Protect(7,8,UINT32_MAX-2u) && protect.Contains(7,8,1));
    assert(!protect.Contains(7,8,597));
    assert(eo::MixIndexMemo(1,4096,384,2)!=eo::MixIndexMemo(1,8192,384,2));
    assert(eo::MixIndexMemo(1,4096,384,2)!=eo::MixIndexMemo(1,4096,384,4));
    eo::BoundsTree<4> refit;
    eo::RawBounds moving[]={aabb,aabb};
    assert(refit.Build(moving,2));
    moving[1]={{2.f,0.f,.25f},{3.f,.5f,.75f}};
    assert(refit.Refit(moving,2));
    uint32_t refit_seen=0;
    assert(refit.Visit(identity,false,[](const eo::ScreenBounds&){return false;},
        [&](uint32_t i){refit_seen|=1u<<i;}));
    assert(refit_seen==1u);
    moving[1].min[0]=4.f;
    assert(!refit.Refit(moving,2) && refit.Size()==0);
    eo::DepthContext ctx;
    assert(ctx.Count(3)==0 && ctx.Signature(3)==0);
    ctx.Produce(3,1,4096,300);
    const auto sig=ctx.Signature(3);
    assert(ctx.Count(3)==1 && sig!=0);
    ctx.Produce(3,2,8192,300);
    assert(ctx.Count(3)==2 && ctx.Signature(3)!=sig);
    ctx.Copy();assert(ctx.copy_epoch==1);
    assert(ctx.Count(4)==0 && ctx.Signature(4)==0);
    ctx.Produce(4,1,4096,300);
    assert(ctx.Count(4)==1 && ctx.Signature(4)==sig && ctx.copy_epoch==1);
    assert(eo::PreflightLimit(false)==1024 && eo::PreflightLimit(true)==2048);
    assert(eo::AuditFresh(1,1,10,14) && !eo::AuditFresh(1,1,10,15));
    assert(!eo::AuditFresh(1,2,10,10));
    assert(eo::AuditFresh(2,2,UINT32_MAX-1u,2));
    const uint16_t ix16[]={7,1,65535,9};
    const uint32_t ix32[]={42,3,UINT32_MAX,10};
    uint8_t unaligned16[sizeof(ix16)+1],unaligned32[sizeof(ix32)+1];
    std::memcpy(unaligned16+1,ix16,sizeof(ix16));
    std::memcpy(unaligned32+1,ix32,sizeof(ix32));
    uint32_t normal_lo=0,normal_hi=0;
    assert(dsr::hle::nvn::render_batch::IndexExtrema<uint16_t>(unaligned16+1,4,&normal_lo,&normal_hi));
    assert(normal_lo==1 && normal_hi==65535);
    assert(dsr::hle::nvn::render_batch::IndexExtrema<uint32_t>(unaligned32+1,4,&normal_lo,&normal_hi));
    assert(normal_lo==3 && normal_hi==UINT32_MAX);
    assert(!dsr::hle::nvn::render_batch::IndexExtrema<uint32_t>(unaligned32+1,0,&normal_lo,&normal_hi));
    std::puts("Enhanced Occlusion temporal policy: PASS");
}

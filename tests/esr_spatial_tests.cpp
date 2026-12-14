#include "hle/nvn/enhanced_super_resolution/spatial_policy.h"
#include "hle/nvn/enhanced_super_resolution/spatial_math.h"
#include "hle/nvn/enhanced_super_resolution/mobile_policy.h"
#include "hle/nvn/enhanced_super_resolution/depth_math.h"
#include "hle/nvn/enhanced_super_resolution/temporal_policy.h"
#include <limits>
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
    assert(ValidDepth({0,0.5,0.99,1}));
    assert(!ValidDepth({0,0,0,std::numeric_limits<double>::quiet_NaN()}));
    assert(!ValidDepth({0,0,0,1.1}));
    assert(DepthGap(1,1)==0&&DepthGap(0.5,1)>0.99);
    assert(Mismatch(0.1,0.99,0)==0&&Mismatch(0.1,0.99,1)==1);
    Affinities gap{};
    for(unsigned i=0;i<4;++i)for(unsigned j=0;j<4;++j)
        gap[i][j]=(i%2)!=(j%2)?1:0;
    for(int x=0;x<=32;++x)for(int y=0;y<=32;++y){
        const auto w=BilinearWeights(x/32.0,y/32.0);
        const auto v=LayerWeights(w,gap,0.85);
        const auto same=LayerWeights(w,{},0.85);
        double sum=0;
        for(unsigned i=0;i<4;++i){
            assert(v[i]>=0&&v[i]<=1);
            if(w[i]==0)assert(v[i]==0);
            assert(near(w[i],same[i]));sum+=v[i];
        }
        assert(near(sum,1));
        const double left=v[0]+v[2],p=w[0]+w[2];
        if(p>0.5)assert(left+1e-10>=p);
        if(p<0.5)assert(left-1e-10<=p);
        if(p==0.5)assert(near(left,0.5));
    }
    // Both cells sharing an edge agree even when their unused corners
    // have unrelated depths/affinities.
    Affinities other{};other[0][2]=other[2][0]=1;
    const auto left=LayerWeights(BilinearWeights(1,0.3),gap,0.85);
    const auto right=LayerWeights(BilinearWeights(0,0.3),{},0.85);
    assert(near(left[1],right[0])&&near(left[3],right[2]));
    const auto edge=LayerWeights(BilinearWeights(0,0.3),other,0.85);
    assert(edge[0]>right[0]&&edge[2]<right[2]);
    static_assert(TemporalExtent(640,360,1280,720));
    static_assert(!TemporalExtent(1280,720,1280,720));
    static_assert(!TemporalExtent(1920,1080,3840,2160));
    static_assert(TemporalStrength(120)==1.f&&TemporalStrength(-1)==0.f);
    ResolveHistory history;
    ResolveKey key{1280,720,37,3,0,1,true};
    assert(!history.CanRead(0,10,1,key));
    history.Commit(0,10,1,key);
    assert(history.CanRead(0,11,1,key));
    assert(history.HasPrevious(0,11,1));
    assert(!history.HasPrevious(1,11,1)&&!history.HasPrevious(0,11,2));
    assert(!history.HasPrevious(0,12,1));
    assert(!history.CanRead(1,11,1,key)&&!history.CanRead(0,12,1,key));
    assert(!history.CanRead(0,11,2,key));
    auto changed=key;changed.quality=2;assert(!history.CanRead(0,11,1,changed));
    history.Commit(1,UINT32_MAX,2,key);assert(history.CanRead(1,0,2,key));
    history.Reset();assert(!history.CanRead(1,0,2,key));
    TemporalBudget tb;
    for(int k=0;k<11;++k)tb.Update(true,0.1,20,16.67,true);
    assert(!tb.Allowed());
    for(int k=0;k<60;++k)tb.Update(true,0.1,0,16.67,true);
    assert(!tb.Allowed());
    for(int k=0;k<52;++k)tb.Update(true,0.1,9,16.67,true);
    assert(tb.Allowed());
    tb.Update(false,0.1,20,16.67,true);assert(tb.Allowed());
    MemoryRecovery recovery;
    using namespace std::chrono_literals;
    const MemoryRecovery::Time start{};
    assert(recovery.Observe(start,false,false));
    assert(!recovery.Observe(start,true,false));
    assert(!recovery.Allowed(start+4s));
    assert(!recovery.Observe(start+4s,false,true));
    assert(!recovery.Observe(start+8s,false,false));
    assert(recovery.Observe(start+9s,false,false));
    assert(!recovery.Observe(start+10s,false,true));
    assert(recovery.Observe(start+15s,false,false));
    std::puts("ESR spatial, depth, budget, temporal stability and recovery: PASS");
}

#include "hle/nvn/enhanced_frame_generation/flow_policy.h"
#include <cassert>
#include <cmath>
#include <cstdio>
using namespace dsr::hle::nvn::efg;
int main() {
    const auto a=FlowGeometry(1280,720,8);
    assert(a.luma_w==320&&a.luma_h==180&&a.coarse_w==54&&a.coarse_h==30);
    assert(a.fine_w==160&&a.fine_h==90&&a.reverse);
    const auto b=FlowGeometry(1521,721,16);
    assert(b.luma_w==381&&b.luma_h==181&&b.fine_w==96&&b.fine_h==46&&!b.reverse);
    assert(FlowGeometry(1,1,0).coarse_w==1);
    assert(FlowGeometry(1280,720,12).reverse);
    assert(std::fabs(EncodeMotion(0.f)*255.f-128.f)<0.0001f);
    for(int v=-96;v<=96;++v) {
        const float q=std::round(EncodeMotion(float(v))*255.f)/255.f;
        assert(std::fabs(DecodeMotion(q)-float(v))<=0.39f);
        assert(std::fabs(DecodeMotion(EncodeMotion(float(v)))-float(v))<0.0001f);
    }
    assert(std::fabs(DecodeMotion(EncodeMotion(500.f))-96.f)<0.0001f);
    assert(std::fabs(DecodeMotion(EncodeMotion(-500.f))+96.f)<0.0001f);
    std::puts("Enhanced Frame Generation flow policy: PASS");
}

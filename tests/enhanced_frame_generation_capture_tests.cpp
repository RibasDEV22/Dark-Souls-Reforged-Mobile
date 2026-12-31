#include "hle/nvn/enhanced_frame_generation/capture.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <limits>

using namespace dsr::hle::nvn::efg;
int main() {
    History h;
    Frame a{};
    a.id = 42; a.width = 1280; a.height = 720; a.format = 37; a.clean_hud = true;
    a.time = Clock::time_point{} + std::chrono::seconds(1);
    a.camera = {{1,0,0},{0,1,0},{0,0,1},1.f,1.f,true};
    assert(h.Inspect(a).reject == Reject::Warmup);
    h.Commit(a);
    Frame b = a; ++b.id; b.time += std::chrono::milliseconds(33);
    b.current_depth_verified = true;
    auto p = h.Inspect(b);
    assert(p.valid() && std::fabs(p.seconds-0.033f)<0.0001f);
    assert(p.current.current_depth_verified && !p.previous.current_depth_verified);
    auto m = CameraMotionAtNdc(p,0.5f,-0.5f);
    assert(m.valid && std::fabs(m.x)<0.0001f && std::fabs(m.y)<0.0001f);
    const float theta=0.05f, s=std::sin(theta), c=std::cos(theta);
    b.camera.right={c,0,-s}; b.camera.forward={s,0,c};
    p=h.Inspect(b); m=CameraMotionAtNdc(p,0,0);
    assert(m.valid && std::fabs(m.x+std::tan(theta))<0.0001f && std::fabs(m.y)<0.0001f);
    b.camera.forward={1,0,0};
    assert(!CameraMotionAtNdc(h.Inspect(b),0,0).valid);
    b=a; ++b.id; b.time+=std::chrono::milliseconds(33); b.camera.sx=1.2f;
    assert(!RotationCompatible(h.Inspect(b)));
    b.camera=a.camera; b.camera.right.x=std::numeric_limits<float>::quiet_NaN();
    assert(!RotationCompatible(h.Inspect(b)));
    b.camera=a.camera;
    assert(!CameraMotionAtNdc(h.Inspect(b),2,0).valid);
    b.width=640; assert(h.Inspect(b).reject==Reject::Geometry);
    b.width=a.width; b.format=43; assert(h.Inspect(b).reject==Reject::Geometry);
    b.format=a.format; b.clean_hud=false; assert(h.Inspect(b).reject==Reject::Geometry);
    b.clean_hud=true; ++b.id; assert(h.Inspect(b).reject==Reject::Gap);
    --b.id; b.time=a.time; assert(h.Inspect(b).reject==Reject::Cadence);
    b.time=a.time+std::chrono::milliseconds(101); assert(h.Inspect(b).reject==Reject::Cadence);
    b.time=a.time-std::chrono::milliseconds(1); assert(h.Inspect(b).reject==Reject::Cadence);
    b.time=a.time+std::chrono::milliseconds(33); b.width=0;
    assert(h.Inspect(b).reject==Reject::Invalid);
    h.Commit(b); b.width=a.width; assert(h.Inspect(b).reject==Reject::Warmup);
    a.id=UINT32_MAX; h.Commit(a); b=a; b.id=0; b.time+=std::chrono::milliseconds(33);
    assert(h.Inspect(b).valid());
    h.Reset(); assert(h.Inspect(b).reject==Reject::Warmup);
    std::puts("Enhanced Frame Generation capture: PASS");
}

#include "hle/nvn/enhanced_frame_generation/reconstruction_policy.h"
#include <cassert>
#include <cmath>
#include <cstdio>
using namespace dsr::hle::nvn::efg;
int main() {
    assert(SceneCutScore(0,1,0,0.03f,0)==0);
    assert(SceneCutScore(0.25f,0,0.05f,0.04f,0.1f)>0.65f);
    assert(SceneCutScore(0.25f,0.95f,0,0.04f,0.25f)<0.25f);
    assert(SceneCutScore(0.04f,0.0f,0.7f,0.04f,0.01f)<0.25f);
    assert(SceneCutScore(0.8f,0,0,0,0.8f)>0.65f);
    assert(SceneCutScore(0.15f,0,0,0.03f,0.1f)>0);
    auto p=UniformWarp(0.5f,0.2f,0.5f);
    assert(std::fabs(p.previous-0.4f)<1e-6f&&std::fabs(p.current-0.6f)<1e-6f);
    p=UniformWarp(0.5f,-0.2f,0.25f);
    assert(std::fabs(p.previous-0.55f)<1e-6f&&std::fabs(p.current-0.35f)<1e-6f);
    p=UniformWarp(0.5f,0.2f,0);
    assert(p.previous==0.5f);
    p=UniformWarp(0.5f,0.2f,1);
    assert(p.current==0.5f);
    std::puts("Enhanced Frame Generation reconstruction policy: PASS");
}

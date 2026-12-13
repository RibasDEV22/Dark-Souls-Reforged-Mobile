#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
namespace dsr::hle::nvn::temporal {
enum class Stage : uint32_t { Luma, Flow, Resolve, Hud, History, Count };
inline constexpr uint32_t kStageCount=uint32_t(Stage::Count);
inline constexpr uint32_t kQueryCount=kStageCount*2;
inline uint64_t TickDelta(uint64_t a,uint64_t b,uint32_t bits) {
    if(!bits || bits>64) return 0;
    const uint64_t delta=b-a;
    return bits==64?delta:delta&((uint64_t(1)<<bits)-1);
}
struct Timings {
    std::array<double,kStageCount> ms{};
    double Total() const {double t=0;for(double v:ms)t+=v;return t;}
};
struct Profile {
    uint32_t samples=0;
    double mean=0,peak=0;
    Timings stages{};
    void Add(const Timings& t) {
        for(double v:t.ms) if(!std::isfinite(v)||v<0||v>100) return;
        const double total=t.Total();
        if(!std::isfinite(total)||total<0||total>100) return;
        const double alpha=samples?0.15:1.0;
        mean+=(total-mean)*alpha;
        peak=std::max(total,peak*0.97);
        for(uint32_t i=0;i<kStageCount;++i) stages.ms[i]+=(t.ms[i]-stages.ms[i])*alpha;
        samples=std::min(samples+1,1000000u);
    }
    void Reset(){*this={};}
};
} // namespace dsr::hle::nvn::temporal

#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
namespace dsr::hle::nvn::efg {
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
// Separate render-thread policy. Timings are fence-completed and sampled
// asynchronously; only a new sample may advance the EFG cost hysteresis.
class Budget {
public:
    void Reset(){*this={};}
    void Update(double cadence,double gpu,double efg_ms,bool fresh) {
        if(!std::isfinite(cadence)||cadence<=0||cadence>180) {Reset();return;}
        const bool cost_bad=fresh&&efg_ms>Limit();
        const bool slow=cadence>42||gpu>31||cost_bad;
        const bool fast=cadence<37&&gpu>0&&gpu<25&&(!fresh||efg_ms<Limit()*0.65);
        bad_=slow?std::min(bad_+1,120):0;
        good_=fast?std::min(good_+1,120):0;
        if(bad_>=8) {
            if(level_<3)++level_;
            bad_=good_=0;
        } else if(good_>=45) {
            if(level_>0)--level_;
            bad_=good_=0;
        }
    }
    int Divisor() const {return level_==0?8:level_==1?12:16;}
    bool Suspended() const {return level_==3;}
    double Limit() const {return level_==0?5.0:level_==1?4.0:3.0;}
private:
    int level_=0,bad_=0,good_=0;
};
} // namespace dsr::hle::nvn::efg

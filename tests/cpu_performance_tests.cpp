#include "hle/os/os.h"
#include "common/performance_policy.h"
#include <atomic>
#include <chrono>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <thread>

namespace dsr::hle::os { void NoteBlocked(bool) {} }
using namespace dsr::hle::os;
static void check(bool ok, const char* message) {
    if (!ok) { std::fprintf(stderr, "%s\n", message); std::exit(1); }
}
int main() {
    using namespace dsr::performance;
    check(ClassifyWorld(false,true,true,true,true,3,true)==WorldActivity::Unknown,"invalid gate");
    check(ClassifyWorld(true,false,true,false,false,0,true)==WorldActivity::Unknown,"pending alone");
    check(ClassifyWorld(true,true,true,false,false,0,false)==WorldActivity::Transition,"warp transition");
    check(ClassifyWorld(true,false,false,true,false,4,false)==WorldActivity::Transition,"native rebuild");
    check(ClassifyWorld(true,false,false,false,false,0,true)==WorldActivity::Gameplay,"stable native gameplay");
    check(ClassifyWorld(true,false,false,false,false,0,false)==WorldActivity::Unknown,"no local actor");
    constexpr int64_t MiB=1024*1024;
    check(CacheBudgetMiB(0,0,0,false)==0 && CacheBudgetMiB(0,0,0,true)==24,"invalid and low memory");
    check(CacheBudgetMiB(300*MiB,200*MiB,8192*MiB,false)==24,"small headroom");
    check(CacheBudgetMiB(800*MiB,200*MiB,8192*MiB,false)==48,"medium headroom");
    check(CacheBudgetMiB(2000*MiB,200*MiB,4096*MiB,false)==48,"small RAM tier");
    check(CacheBudgetMiB(2000*MiB,200*MiB,8192*MiB,false)==96,"normal headroom");
    check(GeometryCeilingMiB(192,24)==64 && GeometryCeilingMiB(192,48)==128 &&
          GeometryCeilingMiB(192,96)==192 && GeometryCeilingMiB(32,24)==32,"geometry allocation limits");
    TransitionFilter filter;
    check(filter.Observe(WorldActivity::Transition,100)==WorldActivity::Transition,"transition entry");
    check(filter.Observe(WorldActivity::Unknown,500)==WorldActivity::Transition,"transient unknown");
    check(filter.Observe(WorldActivity::Gameplay,600)==WorldActivity::Transition,"first stable sample");
    check(filter.Observe(WorldActivity::Gameplay,700)==WorldActivity::Gameplay,"second stable sample");
    check(filter.Observe(WorldActivity::Transition,800)==WorldActivity::Transition &&
          filter.Observe(WorldActivity::Unknown,1801)==WorldActivity::Unknown,"transition expires");
    check(RecoverCacheMiB(24,96)==48 && RecoverCacheMiB(48,96)==96 && RecoverCacheMiB(48,48)==48,"bounded recovery");
    check(AutoCeiling(144,false)==60 && AutoCeiling(45,false)==45 && AutoCeiling(144,true)==30, "auto ceiling");
    constexpr int rates[] = {60,30,20,15};
    check(NextEffectiveLower(rates,4,0,60)==1 && NextEffectiveLower(rates,4,0,45)==1 && NextEffectiveLower(rates,4,0,30)==2 && NextEffectiveLower(rates,4,3,30)==4, "effective downgrade");
    check(EffectiveAutoRate(60,30,false)==30 && EffectiveAutoRate(20,144,true)==20 && EffectiveAutoRate(60,144,false)==60, "effective auto rate");
    check(PrehashFits(0,512*1024) && !PrehashFits(0,512*1024+1) &&
          !PrehashFits(2*MiB,1) && !PrehashFits(0,0),"bounded speculative hashing");
    check(!RefreshChanged(16666667,16690000) && !RefreshChanged(8333333,8400000) &&
          RefreshChanged(16666667,8333333) && RefreshChanged(0,8333333) &&
          RefreshChanged(8333333,0),"refresh mode hysteresis");
    check(RebasePacing(60,30,false,16000000) && RebasePacing(60,60,true,16000000) &&
          RebasePacing(60,60,false,kMaxWorkNs+1) && !RebasePacing(60,60,false,16000000),"pacing discontinuities");
    check(!ValidWork(0) && !ValidWork(-1) && ValidWork(kMaxWorkNs) && !ValidWork(kMaxWorkNs+1), "adaptive work bounds");
    check(!FreshGpu(10,0) && !FreshGpu(9,10) && FreshGpu(kGpuFreshNs+1,1) && !FreshGpu(kGpuFreshNs+2,1), "GPU freshness bounds");
    check(!ValidGpu(0) && !ValidGpu(-1) && !ValidGpu(1001) && !ValidGpu(NAN) && ValidGpu(16.67), "GPU sample validation");
    const int64_t edges[] = {INT64_MIN, INT64_MIN/12-1, INT64_MIN/12, INT64_MIN/625-1,
        INT64_MIN/625, -625, -12, -1, 0, 1, 12, 625, INT64_MAX/625,
        INT64_MAX/625+1, INT64_MAX/12, INT64_MAX/12+1, INT64_MAX};
    for (int64_t v : edges) {
        check(NsToTicks(v)==int64_t((__int128)v*12/625), "ns edge");
        check(TicksToNs(v)==int64_t((__int128)v*625/12), "tick edge");
    }
    std::mt19937_64 rng(42);
    for (int i=0;i<100000;++i) {
        const int64_t v=static_cast<int64_t>(rng());
        check(NsToTicks(v)==int64_t((__int128)v*12/625), "ns random");
        check(TicksToNs(v)==int64_t((__int128)v*625/12), "tick random");
    }
    auto seen=WaitEpoch();
    BumpWaitEpoch();
    check(WaitForEpochChange(seen,0), "pre-registration bump");
    check(!WaitForEpochChange(WaitEpoch(),1000000), "unchanged timeout");
    std::atomic<int> request{0}, completed{0};
    constexpr int rounds=1000;
    std::thread consumer([&] {
        for(int i=1;i<=rounds;++i) {
            const auto epoch=WaitEpoch();
            request.store(i,std::memory_order_release);
            check(WaitForEpochChange(epoch,250000000), "lost epoch wake");
            completed.store(i,std::memory_order_release);
        }
    });
    for(int i=1;i<=rounds;++i) {
        while(request.load(std::memory_order_acquire)<i) std::this_thread::yield();
        if(i%2==0) std::this_thread::sleep_for(std::chrono::microseconds(20));
        BumpWaitEpoch();
        while(completed.load(std::memory_order_acquire)<i) std::this_thread::yield();
    }
    consumer.join();
    std::puts("CPU timing and wake protocol: PASS");
}

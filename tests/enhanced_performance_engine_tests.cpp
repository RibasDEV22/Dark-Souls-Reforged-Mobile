#include "hle/nvn/enhanced_performance/engine.h"

#include <cassert>
#include <cstdint>

using namespace dsr::hle::nvn::enhanced_performance;

static Telemetry Sample(uint64_t cpu, uint64_t gpu, uint16_t thermal = 0, uint16_t memory = 0) {
    Telemetry sample{};
    sample.valid = true;
    sample.frame_timing_valid = true;
    sample.target_frame_ns = 16'666'667;
    sample.cpu_frame_ns = cpu;
    sample.gpu_frame_ns = gpu;
    sample.thermal_pressure = thermal;
    sample.memory_pressure = memory;
    return sample;
}

static Telemetry MissingFrameTiming() {
    Telemetry sample{};
    sample.valid = true;
    sample.target_frame_ns = 16'666'667;
    return sample;
}

int main() {
    Engine engine;

    // Missing/stale telemetry must not mutate the current policy state.
    const BudgetPlan no_data = engine.Update({});
    assert(no_data.tier == Tier::Normal);

    const BudgetPlan normal = engine.Update(Sample(8'000'000, 9'000'000));
    assert(normal.tier == Tier::Normal);
    assert(normal.max_pending_gpu_tasks == 96);
    assert(normal.For(Workload::ShaderPrecompile).Enabled());
    assert(normal.For(Workload::GeometryPrehash).max_jobs == 512);
    assert(normal.For(Workload::GeometryPrehash).max_bytes == (2u << 20));
    assert(normal.For(Workload::TextureBackgroundConversion).max_jobs == 3);
    assert(normal.For(Workload::TextureBackgroundConversion).max_bytes == (72u << 20));

    // Elevated pressure halves the permitted pending texture-conversion window.
    Engine elevated_engine;
    elevated_engine.Update(Sample(15'000'000, 15'000'000));
    const BudgetPlan elevated = elevated_engine.Update(Sample(15'000'000, 15'000'000));
    assert(elevated.tier == Tier::Elevated);
    assert(elevated.max_pending_gpu_tasks == 64);
    assert(elevated.For(Workload::TextureBackgroundConversion).max_jobs == 2);
    assert(elevated.For(Workload::TextureBackgroundConversion).max_bytes == (48u << 20));
    assert(elevated.For(Workload::TextureBackgroundConversion).max_time_us == 3000);

    // Pressure rises quickly, but a single noisy frame does not change tiers.
    engine.Update(Sample(22'000'000, 22'000'000));
    assert(engine.CurrentTier() == Tier::Normal);
    const BudgetPlan high = engine.Update(Sample(22'000'000, 22'000'000));
    assert(high.tier == Tier::High);
    assert(high.max_pending_gpu_tasks == 32);
    assert(high.For(Workload::GeometryMaintenance).max_jobs == 0);
    assert(high.For(Workload::GeometryPrehash).max_jobs == 64);
    assert(high.For(Workload::GeometryPrehash).max_bytes == (256u << 10));
    assert(high.For(Workload::PipelineWarmup).max_jobs == 0);
    assert(high.For(Workload::TextureBackgroundConversion).max_jobs == 1);
    assert(high.For(Workload::TextureBackgroundConversion).max_bytes == (24u << 20));
    // No GPU timestamp is unknown, not a low-cost frame; keep the current tier.
    assert(engine.Update(MissingFrameTiming()).tier == Tier::High);

    // A critical platform signal disables optional background work immediately.
    const BudgetPlan critical = engine.Update(Sample(8'000'000, 8'000'000, 1000, 0));
    assert(critical.tier == Tier::Critical);
    // Critical pressure still preserves a small queue so required rendering progresses.
    assert(critical.max_pending_gpu_tasks == 16);
    for (const TaskQuota& quota : critical.workloads) {
        assert(quota.max_jobs == 0);
        assert(quota.max_time_us == 0);
        assert(quota.max_bytes == 0);
    }

    // Recovery is deliberately slow and steps down one tier at a time.
    const Telemetry calm = Sample(7'000'000, 7'000'000);
    for (uint32_t i = 0; i < Engine::kRecoveryFrames - 1; ++i)
        engine.Update(calm);
    assert(engine.CurrentTier() == Tier::Critical);
    engine.Update(calm);
    assert(engine.CurrentTier() == Tier::High);
    for (uint32_t i = 0; i < Engine::kRecoveryFrames; ++i)
        engine.Update(calm);
    assert(engine.CurrentTier() == Tier::Elevated);
    for (uint32_t i = 0; i < Engine::kRecoveryFrames; ++i)
        engine.Update(calm);
    assert(engine.CurrentTier() == Tier::Normal);

    // Reset is deterministic and allocation-free.
    engine.Reset();
    assert(engine.CurrentTier() == Tier::Normal);
    return 0;
}

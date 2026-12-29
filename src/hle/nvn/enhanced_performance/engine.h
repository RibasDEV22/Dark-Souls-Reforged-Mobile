#pragma once

// Enhanced Performance Engine (EPE): bounded admission policy for optional,
// background rendering work. This policy never defers work required to draw
// the current frame (for example, a demanded shader translation or upload).

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace dsr::hle::nvn::enhanced_performance {

enum class Tier : uint8_t {
    Normal = 0,
    Elevated = 1,
    High = 2,
    Critical = 3,
};

enum class Workload : uint8_t {
    ShaderPrecompile = 0,
    GeometryMaintenance,
    GeometryPrehash,
    TextureBackgroundConversion,
    PipelineWarmup,
    OcclusionDiscovery,
    Count,
};

constexpr size_t kWorkloadCount = static_cast<size_t>(Workload::Count);

struct TaskQuota {
    uint16_t max_jobs = 0;
    uint16_t max_time_us = 0;
    uint32_t max_bytes = 0;

    constexpr bool Enabled() const { return max_jobs != 0 && max_time_us != 0; }
};

struct BudgetPlan {
    Tier tier = Tier::Normal;
    // Maximum outstanding command-list tasks (queued + currently executing)
    // allowed in the host render-thread queue. This is backpressure, not GPU
    // command reordering; every accepted task remains FIFO and lossless.
    uint16_t max_pending_gpu_tasks = 96;
    std::array<TaskQuota, kWorkloadCount> workloads{};

    constexpr const TaskQuota& For(Workload workload) const {
        return workloads[static_cast<size_t>(workload)];
    }
};

// Pressure values are normalized to 0..1000 by the platform/backend adapters.
// Frame times are measured durations, not FPS estimates.
struct Telemetry {
    bool valid = false;             // At least one external or frame signal is available.
    bool frame_timing_valid = false; // CPU/GPU frame duration is a fresh measured sample.
    uint64_t target_frame_ns = 0;
    uint64_t cpu_frame_ns = 0;
    uint64_t gpu_frame_ns = 0;
    uint16_t thermal_pressure = 0;
    uint16_t memory_pressure = 0;
};

class Engine {
public:
    static constexpr uint16_t kPressureScale = 1000;
    static constexpr uint16_t kElevatedThreshold = 850;
    static constexpr uint16_t kHighThreshold = 1200;
    static constexpr uint16_t kCriticalThermalThreshold = 990;
    static constexpr uint16_t kCriticalMemoryThreshold = 995;
    static constexpr uint32_t kRecoveryFrames = 90;

    BudgetPlan Update(const Telemetry& telemetry) {
        if (!telemetry.valid) return MakePlan(tier_);

        const uint16_t cpu = FrameLoadPermille(telemetry.cpu_frame_ns, telemetry.target_frame_ns);
        const uint16_t gpu = FrameLoadPermille(telemetry.gpu_frame_ns, telemetry.target_frame_ns);
        const uint16_t thermal = std::min<uint16_t>(telemetry.thermal_pressure, kPressureScale);
        const uint16_t memory = std::min<uint16_t>(telemetry.memory_pressure, kPressureScale);
        // A missing frame-time sample is unknown, not evidence of spare
        // capacity. External critical pressure can still escalate immediately.
        if (!telemetry.frame_timing_valid &&
            thermal < kElevatedThreshold && memory < kElevatedThreshold)
            return MakePlan(tier_);
        const uint16_t pressure = std::max(std::max(cpu, gpu), std::max(thermal, memory));

        Tier requested = Tier::Normal;
        if (thermal >= kCriticalThermalThreshold || memory >= kCriticalMemoryThreshold) {
            requested = Tier::Critical;
        } else if (pressure >= kHighThreshold) {
            requested = Tier::High;
        } else if (pressure >= kElevatedThreshold) {
            requested = Tier::Elevated;
        }

        Observe(requested);
        return MakePlan(tier_);
    }

    void Reset() {
        tier_ = Tier::Normal;
        rising_frames_ = 0;
        recovery_frames_ = 0;
    }

    Tier CurrentTier() const { return tier_; }

private:
    static uint16_t FrameLoadPermille(uint64_t elapsed_ns, uint64_t target_ns) {
        if (!elapsed_ns || !target_ns) return 0;

        // Frame targets are expected to be within 1 ms..1 s. Bounding values
        // also keeps the integer multiply safe if a stale or malformed sample arrives.
        target_ns = std::max<uint64_t>(1'000'000, std::min<uint64_t>(target_ns, 1'000'000'000));
        elapsed_ns = std::min<uint64_t>(elapsed_ns, 1'500'000'000);
        const uint64_t ratio = (elapsed_ns * kPressureScale) / target_ns;
        return static_cast<uint16_t>(std::min<uint64_t>(ratio, 1500));
    }

    void Observe(Tier requested) {
        if (requested > tier_) {
            recovery_frames_ = 0;
            if (requested == Tier::Critical || ++rising_frames_ >= 2) {
                tier_ = requested;
                rising_frames_ = 0;
            }
            return;
        }

        rising_frames_ = 0;
        if (requested < tier_) {
            if (++recovery_frames_ >= kRecoveryFrames) {
                tier_ = static_cast<Tier>(static_cast<uint8_t>(tier_) - 1);
                recovery_frames_ = 0;
            }
        } else {
            recovery_frames_ = 0;
        }
    }

    static BudgetPlan MakePlan(Tier tier) {
        BudgetPlan plan;
        plan.tier = tier;
        switch (tier) {
            case Tier::Normal: plan.max_pending_gpu_tasks = 96; break;
            case Tier::Elevated: plan.max_pending_gpu_tasks = 64; break;
            case Tier::High: plan.max_pending_gpu_tasks = 32; break;
            case Tier::Critical: plan.max_pending_gpu_tasks = 16; break;
        }

        // Initial safety caps, deliberately conservative. They are scheduler
        // admission limits, not measured performance targets; device profiling
        // must tune them before claiming a speedup.
        switch (tier) {
            case Tier::Normal:
                plan.workloads = {{
                    {3, 900, 256u << 10}, // background shader precompile
                    {2, 350, 128u << 10}, // incremental geometry maintenance
                    {512, 900, 2u << 20}, // speculative geometry prehash
                    {3, 6000, 72u << 20}, // background texture conversion (3 x 24 MiB)
                    {2, 600, 256u << 10}, // predictive pipeline warmup
                    {4, 250, 0},          // occlusion discovery
                }};
                break;
            case Tier::Elevated:
                plan.workloads = {{
                    {2, 450, 128u << 10},
                    {1, 150, 64u << 10},
                    {256, 450, 1u << 20},
                    {2, 3000, 48u << 20},
                    {1, 200, 128u << 10},
                    {2, 120, 0},
                }};
                break;
            case Tier::High:
                plan.workloads = {{
                    {1, 100, 64u << 10},
                    {0, 0, 0},
                    {64, 220, 256u << 10},
                    {1, 1500, 24u << 20},
                    {0, 0, 0},
                    {1, 60, 0},
                }};
                break;
            case Tier::Critical:
                // Do not schedule optional background work under critical
                // thermal or memory pressure. Demand-driven rendering remains
                // outside this policy and continues to make forward progress.
                plan.workloads = {};
                break;
        }
        return plan;
    }

    Tier tier_ = Tier::Normal;
    uint32_t rising_frames_ = 0;
    uint32_t recovery_frames_ = 0;
};

} // namespace dsr::hle::nvn::enhanced_performance

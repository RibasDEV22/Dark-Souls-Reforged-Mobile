#pragma once

// DSRM Enhanced Optimization Engine: startup analysis and coordination for
// existing compiler/cache systems. It owns telemetry and admission decisions,
// not a duplicate shader compiler or Vulkan pipeline cache.

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>

namespace dsr::hle::nvn::enhanced_optimization {

enum class GraphicsApi : uint8_t { Unknown = 0, Vulkan = 1, OpenGLES = 2 };
enum class GpuFamily : uint8_t { Unknown = 0, Adreno, Mali, Xclipse, PowerVR, AMD, Other };
enum class Stage : uint16_t {
    Idle = 0,
    Analysis = 1,
    RestoreShaderModules = 2,
    WarmupPipelines = 3,
    RepairShaderVariants = 4,
    FinalizeCaches = 5,
};
enum class Status : uint8_t { Idle = 0, Preparing, Ready, Cancelled, Fallback };

enum Capability : uint32_t {
    TextureBC = 1u << 0,
    TextureETC2 = 1u << 1,
    TextureASTC = 1u << 2,
    SamplerAnisotropy = 1u << 3,
    GeometryShader = 1u << 4,
    DynamicRendering = 1u << 5,
    MemoryBudget = 1u << 6,
    DisplayTiming = 1u << 7,
    FragmentShadingRate = 1u << 8,
};

enum RuntimeFlag : uint32_t {
    AsyncPipelines = 1u << 0,
    DynamicFps = 1u << 1,
    UnlockedFps = 1u << 2,
    EnhancedPostFx = 1u << 3,
    EnhancedAO = 1u << 4,
    EnhancedDOF = 1u << 5,
    EnhancedWater = 1u << 6,
    MaliTileTurbo = 1u << 7,
    LateDepth = 1u << 8,
};

struct DeviceProfile {
    GraphicsApi api = GraphicsApi::Unknown;
    GpuFamily family = GpuFamily::Unknown;
    uint32_t vendor_id = 0;
    uint32_t device_id = 0;
    uint32_t driver_version = 0;
    uint32_t api_version = 0;
    uint32_t capabilities = 0;
    uint32_t runtime_flags = 0;
    uint32_t memory_ceiling_mib = 0;
    uint32_t thermal_frame_rate_cap = 0;
    uint32_t target_fps = 0;
    uint32_t display_hz = 0;
    uint8_t pressure_tier = 0;
    std::array<uint8_t, 16> pipeline_cache_uuid{};
    bool custom_driver = false;
    bool valid = false;
    char device_name[64]{};
    char game_build_id[48]{};
};

struct Counters {
    uint32_t shader_modules_total = 0;
    uint32_t shader_modules_restored = 0;
    uint32_t shader_variants_total = 0;
    uint32_t shader_variants_ready = 0;
    uint32_t shader_variants_rebuilt = 0;
    uint32_t shader_variants_failed = 0;
    uint32_t pipelines_total = 0;
    uint32_t pipelines_compiled = 0;
    uint32_t pipelines_rejected = 0;
    uint32_t patches_applied = 0;
    uint32_t patches_skipped = 0;
    uint32_t patches_rolled_back = 0;
    uint64_t pipeline_cache_bytes = 0;
    bool pipeline_cache_valid = false;
    bool pipeline_cache_created = false;
};

struct Snapshot {
    Status status = Status::Idle;
    Stage stage = Stage::Idle;
    DeviceProfile device{};
    Counters counters{};
    bool cancel_requested = false;
    uint64_t progress = 0;
};

class Engine {
public:
    static constexpr uint32_t kProgressMax = 0x00ffffffu;

    void Begin() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            device_ = {};
            counters_ = {};
        }
        cancel_requested_.store(false, std::memory_order_release);
        status_.store(Status::Preparing, std::memory_order_release);
        SetProgress(Stage::Analysis, 0, 0);
    }

    void BeginIfIdle() {
        if (status_.load(std::memory_order_acquire) == Status::Idle ||
            status_.load(std::memory_order_acquire) == Status::Ready ||
            status_.load(std::memory_order_acquire) == Status::Fallback ||
            status_.load(std::memory_order_acquire) == Status::Cancelled)
            Begin();
    }

    void SetProgress(Stage stage, uint32_t done = 0, uint32_t total = 0) {
        done = std::min(done, kProgressMax);
        total = std::min(total, kProgressMax);
        if (total && done > total) done = total;
        stage_.store(stage, std::memory_order_release);
        const uint64_t packed = (uint64_t(stage) << 48) | (uint64_t(total) << 24) | done;
        progress_.store(packed, std::memory_order_release);
    }

    void SetDeviceProfile(const DeviceProfile& profile) {
        std::lock_guard<std::mutex> lock(mutex_);
        device_ = profile;
        device_.device_name[sizeof(device_.device_name) - 1] = '\0';
        device_.game_build_id[sizeof(device_.game_build_id) - 1] = '\0';
    }

    void SetPressureTier(uint8_t tier) {
        std::lock_guard<std::mutex> lock(mutex_);
        device_.pressure_tier = tier;
    }

    void RecordPipelineCache(uint64_t bytes, bool valid, bool created) {
        std::lock_guard<std::mutex> lock(mutex_);
        counters_.pipeline_cache_bytes = bytes;
        counters_.pipeline_cache_valid = valid;
        counters_.pipeline_cache_created = created;
    }

    void RecordShaderModules(uint32_t restored, uint32_t total) {
        std::lock_guard<std::mutex> lock(mutex_);
        counters_.shader_modules_restored += restored;
        counters_.shader_modules_total += total;
    }

    void RecordShaderVariants(uint32_t ready, uint32_t rebuilt, uint32_t failed, uint32_t total) {
        std::lock_guard<std::mutex> lock(mutex_);
        counters_.shader_variants_ready += ready;
        counters_.shader_variants_rebuilt += rebuilt;
        counters_.shader_variants_failed += failed;
        counters_.shader_variants_total += total;
    }

    void RecordPipelines(uint32_t compiled, uint32_t rejected, uint32_t total) {
        std::lock_guard<std::mutex> lock(mutex_);
        counters_.pipelines_compiled += compiled;
        counters_.pipelines_rejected += rejected;
        counters_.pipelines_total += total;
    }

    void RecordPatches(uint32_t applied, uint32_t skipped, uint32_t rolled_back) {
        if (status_.load(std::memory_order_acquire) != Status::Preparing) return;
        std::lock_guard<std::mutex> lock(mutex_);
        counters_.patches_applied += applied;
        counters_.patches_skipped += skipped;
        counters_.patches_rolled_back += rolled_back;
    }

    bool RequestCancel() {
        if (status_.load(std::memory_order_acquire) != Status::Preparing) return false;
        cancel_requested_.store(true, std::memory_order_release);
        return true;
    }

    bool ShouldCancel() const { return cancel_requested_.load(std::memory_order_acquire); }
    bool IsPreparing() const { return status_.load(std::memory_order_acquire) == Status::Preparing; }
    uint64_t PackedProgress() const { return progress_.load(std::memory_order_acquire); }

    void Finish(Status result) {
        status_.store(result, std::memory_order_release);
        stage_.store(Stage::Idle, std::memory_order_release);
        progress_.store(0, std::memory_order_release);
    }

    Snapshot Read() const {
        Snapshot snapshot;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            snapshot.device = device_;
            snapshot.counters = counters_;
        }
        snapshot.status = status_.load(std::memory_order_acquire);
        snapshot.stage = stage_.load(std::memory_order_acquire);
        snapshot.cancel_requested = ShouldCancel();
        snapshot.progress = PackedProgress();
        return snapshot;
    }

    std::string Summary() const {
        const Snapshot s = Read();
        char out[768]{};
        const char* api = s.device.api == GraphicsApi::Vulkan ? "Vulkan" :
                          s.device.api == GraphicsApi::OpenGLES ? "OpenGL ES" : "Graphics API pending";
        const char* cache = s.counters.pipeline_cache_valid ? "validated" :
                            s.counters.pipeline_cache_bytes ? "rejected" :
                            s.counters.pipeline_cache_created ? "new" : "not loaded";
        std::snprintf(out, sizeof(out),
            "%s | %s | driver 0x%08x | target %u FPS / %u Hz | RAM ceiling %u MiB | thermal cap %u FPS | EPE tier %u | cache %s (%llu bytes) | shaders %u restored, %u/%u variants rebuilt/ready | pipelines %u/%u compiled | patches %u applied, %u skipped, %u rolled back",
            s.device.device_name[0] ? s.device.device_name : "GPU not identified",
            api, s.device.driver_version, s.device.target_fps, s.device.display_hz,
            s.device.memory_ceiling_mib, s.device.thermal_frame_rate_cap,
            unsigned(s.device.pressure_tier), cache,
            static_cast<unsigned long long>(s.counters.pipeline_cache_bytes),
            s.counters.shader_modules_restored,
            s.counters.shader_variants_rebuilt + s.counters.shader_variants_ready,
            s.counters.shader_variants_total,
            s.counters.pipelines_compiled, s.counters.pipelines_total,
            s.counters.patches_applied, s.counters.patches_skipped, s.counters.patches_rolled_back);
        return out;
    }

private:
    mutable std::mutex mutex_;
    DeviceProfile device_{};
    Counters counters_{};
    std::atomic<Status> status_{Status::Idle};
    std::atomic<Stage> stage_{Stage::Idle};
    std::atomic<bool> cancel_requested_{false};
    std::atomic<uint64_t> progress_{0};
};

inline Engine& Global() {
    static Engine engine;
    return engine;
}

} // namespace dsr::hle::nvn::enhanced_optimization

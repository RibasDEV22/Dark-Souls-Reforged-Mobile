#include "hle/nvn/enhanced_optimization/engine.h"
#include "hle/nvn/enhanced_optimization/patch_engine.h"

#include <cassert>
#include <cstdint>
#include <cstring>
#include <string>

using namespace dsr::hle::nvn::enhanced_optimization;

int main() {
    Engine engine;
    assert(engine.Read().status == Status::Idle);
    engine.Begin();
    assert(engine.IsPreparing());
    assert(!engine.ShouldCancel());

    engine.SetProgress(Stage::RestoreShaderModules, 3, 6);
    const uint64_t progress = engine.PackedProgress();
    assert(uint16_t(progress >> 48) == uint16_t(Stage::RestoreShaderModules));
    assert(uint32_t((progress >> 24) & 0xffffffu) == 6);
    assert(uint32_t(progress & 0xffffffu) == 3);

    DeviceProfile device{};
    device.api = GraphicsApi::Vulkan;
    device.family = GpuFamily::Xclipse;
    device.vendor_id = 0x144d;
    device.device_id = 0x1234;
    device.driver_version = 0x10203040;
    device.api_version = (1u << 22) | (3u << 12);
    device.capabilities = TextureETC2 | TextureASTC | DynamicRendering;
    device.valid = true;
    std::snprintf(device.device_name, sizeof(device.device_name), "%s", "Test Xclipse");
    std::snprintf(device.game_build_id, sizeof(device.game_build_id), "%s", "TEST_BUILD");
    engine.SetDeviceProfile(device);
    engine.RecordPipelineCache(4096, true, true);
    engine.RecordShaderModules(7, 9);
    engine.RecordShaderVariants(2, 3, 1, 6);
    engine.RecordPipelines(4, 1, 8);
    engine.RecordPatches(2, 5, 1);

    // Device initialization may be entered both from pre-launch and from
    // renderer recovery. BeginIfIdle must not clear data after the active
    // preparation window has already started.
    engine.BeginIfIdle();
    assert(engine.Read().device.valid);
    assert(engine.Read().counters.pipeline_cache_bytes == 4096);

    const Snapshot snapshot = engine.Read();
    assert(snapshot.device.valid);
    assert(snapshot.device.api == GraphicsApi::Vulkan);
    assert(snapshot.device.family == GpuFamily::Xclipse);
    assert(snapshot.device.vendor_id == 0x144d);
    assert(snapshot.counters.pipeline_cache_valid);
    assert(snapshot.counters.pipeline_cache_bytes == 4096);
    assert(snapshot.counters.shader_modules_restored == 7);
    assert(snapshot.counters.shader_modules_total == 9);
    assert(snapshot.counters.shader_variants_ready == 2);
    assert(snapshot.counters.shader_variants_rebuilt == 3);
    assert(snapshot.counters.shader_variants_failed == 1);
    assert(snapshot.counters.pipelines_compiled == 4);
    assert(snapshot.counters.pipelines_rejected == 1);
    assert(snapshot.counters.patches_applied == 2);
    assert(snapshot.counters.patches_skipped == 5);
    assert(snapshot.counters.patches_rolled_back == 1);
    const std::string summary = engine.Summary();
    assert(summary.find("Test Xclipse") != std::string::npos);
    assert(summary.find("validated") != std::string::npos);

    assert(engine.RequestCancel());
    assert(engine.ShouldCancel());
    engine.Finish(Status::Cancelled);
    assert(engine.Read().status == Status::Cancelled);
    assert(engine.PackedProgress() == 0);

    // The registry contains only two source-level SPIR-V transforms today.
    // Empty categories are deliberate: no unverified config/resource/native
    // executable patches are advertised as implemented.
    static_assert(ValidatePatchRegistry());
    assert(PatchCount(PatchCategory::Rendering) == 2);
    assert(PatchCount(PatchCategory::Configuration) == 0);
    assert(PatchCount(PatchCategory::Resource) == 0);
    assert(PatchCount(PatchCategory::NativeCode) == 0);

    const PatchDescriptor* integer = FindPatch(IntegerFold);
    const PatchDescriptor* metadata = FindPatch(StripDebugMetadata);
    assert(integer && metadata);
    assert(ValidatePatchDescriptor(*integer));
    assert(ValidatePatchDescriptor(*metadata));
    assert(PatchCompatible(*integer, kApiVulkan, kVertexStage));
    assert(PatchCompatible(*integer, kApiVulkan, kFragmentStage));
    assert(!PatchCompatible(*integer, kApiOpenGLES, kVertexStage));
    assert(!PatchCompatible(*integer, kApiVulkan, 0));

    PatchDescriptor tampered = *integer;
    ++tampered.version;
    assert(!ValidatePatchDescriptor(tampered));

    // A subsequent run starts with clean counters and a cleared cancel flag.
    engine.BeginIfIdle();
    assert(engine.IsPreparing());
    assert(!engine.ShouldCancel());
    assert(engine.Read().counters.shader_modules_total == 0);
    engine.Finish(Status::Ready);
    assert(engine.Read().status == Status::Ready);
    return 0;
}

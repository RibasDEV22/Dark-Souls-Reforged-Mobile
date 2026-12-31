#include "hle/nvn/enhanced_rendering/live_settings.h"
#include "runtime/runtime.h"
#include "hle/nvn/enhanced_rendering/policy.h"
#include <atomic>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <mutex>
namespace dsr::enhanced_rendering {
namespace {
std::mutex mutex;
std::map<std::string,std::string> pending;
std::atomic<bool> has_pending{false};
std::atomic<bool> developer_allowed{false};
std::atomic<bool> visual_requested{false};
std::atomic<bool> unlit_requested{false};
bool supported(const std::string& k) {
    for (const char* key : {"original_post_fx","enhanced_post_fx","enhanced_grade","enhanced_glow",
        "enhanced_detail","enhanced_vignette","enhanced_visual_test","enhanced_unlit_test","enhanced_bloom","enhanced_exposure","enhanced_ao","enhanced_ao_intensity","enhanced_dof","enhanced_dof_focus","enhanced_motion_blur","enhanced_water","enhanced_water_quality","enhanced_phantom_quality","fxaa","fsr","rcas_only","fsr_half","fsr_sharpness",
        "color_grade","sharp_hud","anisotropy","skip_hidden","skip_prepass","mali_barriers","mali_tile_turbo",
        "late_depth","low_latency","present_mode","adaptive_output","adaptive_output_scale","esr_quality","esr_sharpness","esr_aa","esr_depth","esr_precision","esr_adaptive","esr_temporal","esr_capture","native_frame_repeat","efg_quality","efg_multiplier"})
        if (k == key) return true;
    return false;
}
}
bool QueueSetting(const std::string& key, const std::string& value) {
    if (!supported(key) || key == "original_post_fx") return false; // only safe boot may use original effects
    std::lock_guard<std::mutex> lock(mutex);
    if (key == "enhanced_visual_test" || key == "enhanced_unlit_test") {
        if (value != "0" && (value != "1" || !developer_allowed.load(std::memory_order_acquire))) return false;
        auto& requested = key == "enhanced_visual_test" ? visual_requested :
            unlit_requested;
        requested.store(value == "1", std::memory_order_release);
    }
    pending[key] = value;
    has_pending.store(true, std::memory_order_release);
    return true;
}
void SetDeveloperAccess(bool allowed) {
    std::lock_guard<std::mutex> lock(mutex);
    const bool was = developer_allowed.exchange(allowed, std::memory_order_acq_rel);
    if (!allowed) {
        const bool requested = visual_requested.exchange(false, std::memory_order_acq_rel);
        if (was || requested) pending["enhanced_visual_test"] = "0";
        const bool unlit = unlit_requested.exchange(false, std::memory_order_acq_rel);
        if (was || unlit) pending["enhanced_unlit_test"] = "0";
        if (!pending.empty()) has_pending.store(true, std::memory_order_release);
    }
}
uint32_t LiveEffects(const RuntimeConfig& c) {
    uint32_t effects = Effects(c);
    if ((effects & VisualTest) && (!developer_allowed.load(std::memory_order_acquire) ||
                                  !visual_requested.load(std::memory_order_acquire)))
        effects &= ~uint32_t(VisualTest);
    return effects;
}
bool LiveUnlitTest(const RuntimeConfig& c) {
    return c.enhanced_unlit_test && developer_allowed.load(std::memory_order_acquire) &&
        unlit_requested.load(std::memory_order_acquire);
}
std::map<std::string,std::string> TakeSettings() {
    if (!has_pending.load(std::memory_order_acquire)) return {};
    std::lock_guard<std::mutex> lock(mutex);
    std::map<std::string,std::string> result;
    result.swap(pending);
    has_pending.store(false, std::memory_order_release);
    return result;
}
Change ApplySetting(RuntimeConfig& c, const std::string& k, const std::string& value) {
    const int i = std::atoi(value.c_str());
    const bool b = i != 0;
    const float f = std::strtof(value.c_str(), nullptr);
    if (k == "original_post_fx") c.original_post_fx = b;
    else if (k == "enhanced_post_fx") c.enhanced_post_fx = b;
    else if (k == "enhanced_grade") c.enhanced_grade = b;
    else if (k == "enhanced_glow") c.enhanced_glow = b;
    else if (k == "enhanced_detail") c.enhanced_detail = b;
    else if (k == "enhanced_vignette") c.enhanced_vignette = b;
    else if (k == "enhanced_visual_test") c.enhanced_visual_test = b;
    else if (k == "enhanced_unlit_test") c.enhanced_unlit_test = b;
    else if (k == "enhanced_bloom") c.enhanced_bloom = b;
    else if (k == "enhanced_exposure") c.enhanced_exposure = b;
    else if (k == "enhanced_ao") c.enhanced_ao = b;
    else if (k == "enhanced_ao_intensity") c.enhanced_ao_intensity = std::clamp(i,0,200);
    else if (k == "enhanced_dof") c.enhanced_dof = b;
    else if (k == "enhanced_water") c.enhanced_water = b;
    else if (k == "enhanced_water_quality") c.enhanced_water_quality = std::clamp(i,0,3);
    else if (k == "enhanced_phantom_quality") c.enhanced_phantom_quality = std::clamp(i,0,4);
    else if (k == "enhanced_motion_blur") c.enhanced_motion_blur = std::clamp(i,0,3);
    else if (k == "enhanced_dof_focus") c.enhanced_dof_focus = std::clamp(i,0,2);
    else if (k == "fxaa") c.fxaa = std::clamp(i,0,9);
    else if (k == "fsr") c.fsr = b;
    else if (k == "rcas_only") c.rcas_only = b;
    else if (k == "fsr_half") c.fsr_half = b;
    else if (k == "fsr_sharpness" && std::isfinite(f)) c.fsr_sharpness = std::clamp(f,0.0f,1.0f);
    else if (k == "color_grade") c.color_grade = std::clamp(i,0,3);
    else if (k == "sharp_hud") c.sharp_hud = b;
    else if (k == "anisotropy") c.anisotropy = std::clamp(i,-1,16);
    else if (k == "skip_hidden") c.skip_hidden = std::clamp(i,0,2);
    else if (k == "skip_prepass") c.skip_prepass = std::clamp(i,0,2);
    else if (k == "mali_barriers") c.mali_barriers = b;
    else if (k == "mali_tile_turbo") c.mali_tile_turbo = b;
    else if (k == "late_depth") c.late_depth = b;
    else if (k == "esr_quality") c.esr_quality = std::clamp(i,0,4);
    else if (k == "esr_precision") c.esr_precision = std::clamp(i,0,2);
    else if (k == "esr_adaptive") c.esr_adaptive = b;
    else if (k == "esr_depth") c.esr_depth = std::clamp(i,0,100);
    else if (k == "esr_aa") c.esr_aa = std::clamp(i,0,100);
    else if (k == "esr_sharpness") c.esr_sharpness = std::clamp(i,0,100);
    else if (k == "esr_temporal") c.esr_temporal = std::clamp(i,0,100);
    else if (k == "esr_capture") c.esr_capture = b;
    else if (k == "native_frame_repeat") {
        __atomic_store_n(&c.native_frame_repeat, b, __ATOMIC_RELEASE);
        return Change::Swapchain;
    }
    else if (k == "efg_quality") { c.efg_quality = std::clamp(i,0,4); return Change::Swapchain; }
    else if (k == "efg_multiplier") { c.efg_multiplier = std::clamp(i,2,4); return Change::Swapchain; }
    else if (k == "low_latency") { c.low_latency = b; return Change::Swapchain; }
    else if (k == "present_mode" && (value == "fifo" || value == "mailbox")) { c.present_mode = value; return Change::Swapchain; }
    else if (k == "adaptive_output") { c.adaptive_output = b; return Change::Swapchain; }
    else if (k == "adaptive_output_scale" && std::isfinite(f)) { c.adaptive_output_scale = std::clamp(f,0.5f,1.0f); return Change::Swapchain; }
    else return Change::None;
    return Change::Frame;
}
}

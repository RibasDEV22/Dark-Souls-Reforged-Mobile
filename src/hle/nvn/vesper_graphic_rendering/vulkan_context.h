#pragma once

#include <cstdint>

namespace dsr::hle::nvn::vesper_graphic_rendering {

// ABI-compatible opaque equivalents of Vulkan's PFN_vkVoidFunction and
// PFN_vkGetInstanceProcAddr. Keeping this view Vulkan-header independent lets
// backend.h remain usable by null-backend and host-test targets.
#if defined(_WIN32) && (defined(_M_IX86) || defined(__i386__))
#define DSR_VGR_VK_CALL __stdcall
#else
#define DSR_VGR_VK_CALL
#endif
using VulkanVoidFunction = void (DSR_VGR_VK_CALL *)();
using VulkanGetInstanceProcAddr =
    VulkanVoidFunction (DSR_VGR_VK_CALL *)(void* instance, const char* name);
#undef DSR_VGR_VK_CALL

// Non-owning snapshot of the Vulkan device shared with a future Filament
// backend. The opaque handles are valid only for device_generation. A caller
// must not keep using them after that generation is replaced.
struct VulkanContextSnapshot {
    void* instance = nullptr;
    void* physical_device = nullptr;
    void* device = nullptr;
    void* original_graphics_queue = nullptr;
    void* filament_graphics_queue = nullptr;
    VulkanGetInstanceProcAddr get_instance_proc_addr = nullptr;

    std::uint32_t graphics_queue_family_index = UINT32_MAX;
    std::uint32_t original_graphics_queue_index = UINT32_MAX;
    std::uint32_t filament_graphics_queue_index = UINT32_MAX;
    std::uint64_t device_generation = 0;
    bool custom_driver = false;

    bool IsUsable() const noexcept {
        return instance && physical_device && device && original_graphics_queue &&
               filament_graphics_queue && get_instance_proc_addr &&
               graphics_queue_family_index != UINT32_MAX &&
               original_graphics_queue_index != UINT32_MAX &&
               filament_graphics_queue_index != UINT32_MAX &&
               device_generation != 0;
    }
};

} // namespace dsr::hle::nvn::vesper_graphic_rendering

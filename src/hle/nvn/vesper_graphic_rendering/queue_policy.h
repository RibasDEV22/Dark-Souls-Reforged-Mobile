#pragma once

#include <cstdint>

namespace dsr::hle::nvn::vesper_graphic_rendering {

// Queue 0 remains owned by DSRM's original Vulkan renderer. When Vesper is
// requested, reserve queue 1 only if the selected graphics family exposes it.
// Keep this policy independent of Vulkan headers so it can be host-tested.
struct GraphicsQueuePlan {
    std::uint32_t device_queue_count = 0;
    std::uint32_t original_queue_index = 0;
    std::uint32_t filament_queue_index = 0;
    bool filament_reserved = false;
};

constexpr GraphicsQueuePlan PlanGraphicsQueues(std::uint32_t available_queues,
                                                bool vesper_requested) noexcept {
    if (available_queues == 0) return {};
    if (vesper_requested && available_queues >= 2) return {2, 0, 1, true};
    return {1, 0, 0, false};
}

} // namespace dsr::hle::nvn::vesper_graphic_rendering

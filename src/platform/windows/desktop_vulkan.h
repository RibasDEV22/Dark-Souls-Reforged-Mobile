#pragma once
#include "platform/vulkan_surface.h"
#include <string>

namespace dsr::desktop {
// Owns the native window and Vulkan handles in dependency order. No guest code
// is executed here: these same platform interfaces will serve the NVN runtime.
class VulkanHost {
public:
    VulkanHost() = default;
    ~VulkanHost();
    VulkanHost(const VulkanHost&) = delete;
    VulkanHost& operator=(const VulkanHost&) = delete;
    bool Open(std::string& error);
    void ReleaseProbe(); // retain HWND, release probe Vulkan handles before shared renderer starts
    HWND Window() const { return window_; }
    VkInstance Instance() const { return instance_; }
    VkSurfaceKHR Surface() const { return surface_; }
    VkPhysicalDevice PhysicalDevice() const { return physical_; }
    uint32_t QueueFamily() const { return queue_family_; }
    const VkPhysicalDeviceProperties& Properties() const { return properties_; }
    const VkPhysicalDeviceFeatures& Features() const { return features_; }
    uint32_t LoaderVersion() const { return loader_version_; }
private:
    HWND window_ = nullptr;
    VkInstance instance_ = VK_NULL_HANDLE;
    VkSurfaceKHR surface_ = VK_NULL_HANDLE;
    VkPhysicalDevice physical_ = VK_NULL_HANDLE;
    PFN_vkDestroyInstance destroy_instance_ = nullptr;
    PFN_vkDestroySurfaceKHR destroy_surface_ = nullptr;
    VkPhysicalDeviceProperties properties_{};
    VkPhysicalDeviceFeatures features_{};
    uint32_t queue_family_ = UINT32_MAX;
    uint32_t loader_version_ = VK_API_VERSION_1_0;
};
} // namespace dsr::desktop

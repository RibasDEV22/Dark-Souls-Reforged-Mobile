#pragma once
#include "platform/vulkan_surface.h"
#include <algorithm>
#include <cstring>
#include <vector>

namespace dsr::platform::vulkan {
struct PresentDevice {
    VkPhysicalDevice physical = VK_NULL_HANDLE;
    VkPhysicalDeviceProperties properties{};
    uint32_t family = UINT32_MAX, timestamp_bits = 0;
};
// The NVN backend owns one graphics/present queue. Sort by eligibility first,
// then prefer the discrete GPU, with no vendor-specific assumptions.
inline PresentDevice PickPresentDevice(PFN_vkGetInstanceProcAddr get, VkInstance instance, VkSurfaceKHR surface) {
    PresentDevice result{};
    if (!get || !instance || !surface) return result;
#define DSR_RESOLVE(name) auto name = reinterpret_cast<PFN_##name>(get(instance, #name))
    DSR_RESOLVE(vkEnumeratePhysicalDevices);
    DSR_RESOLVE(vkGetPhysicalDeviceProperties);
    DSR_RESOLVE(vkGetPhysicalDeviceQueueFamilyProperties);
    DSR_RESOLVE(vkGetPhysicalDeviceSurfaceSupportKHR);
    DSR_RESOLVE(vkEnumerateDeviceExtensionProperties);
#undef DSR_RESOLVE
    if (!vkEnumeratePhysicalDevices || !vkGetPhysicalDeviceProperties || !vkGetPhysicalDeviceQueueFamilyProperties ||
        !vkGetPhysicalDeviceSurfaceSupportKHR || !vkEnumerateDeviceExtensionProperties) return result;
    uint32_t count=0;
    if(vkEnumeratePhysicalDevices(instance,&count,nullptr)!=VK_SUCCESS||!count)return result;
    std::vector<VkPhysicalDevice> devices(count);
    if(vkEnumeratePhysicalDevices(instance,&count,devices.data())!=VK_SUCCESS)return result;
    devices.resize(count);
    int best=-1;
    for(auto device:devices){
        VkPhysicalDeviceProperties p{};
        vkGetPhysicalDeviceProperties(device,&p);
        if(p.apiVersion<VK_API_VERSION_1_1)continue;
        uint32_t ne=0;
        if(vkEnumerateDeviceExtensionProperties(device,nullptr,&ne,nullptr)!=VK_SUCCESS||!ne)continue;
        std::vector<VkExtensionProperties> ext(ne);
        if(vkEnumerateDeviceExtensionProperties(device,nullptr,&ne,ext.data())!=VK_SUCCESS)continue;
        ext.resize(ne);
        if(std::none_of(ext.begin(),ext.end(),[](const auto& e){return strcmp(e.extensionName,VK_KHR_SWAPCHAIN_EXTENSION_NAME)==0;}))continue;
        uint32_t nq=0;vkGetPhysicalDeviceQueueFamilyProperties(device,&nq,nullptr);
        if(!nq)continue;
        std::vector<VkQueueFamilyProperties> q(nq);
        vkGetPhysicalDeviceQueueFamilyProperties(device,&nq,q.data());
        for(uint32_t i=0;i<nq;++i){
            VkBool32 ok=VK_FALSE;
            if(!q[i].queueCount||!(q[i].queueFlags&VK_QUEUE_GRAPHICS_BIT)||
                vkGetPhysicalDeviceSurfaceSupportKHR(device,i,surface,&ok)!=VK_SUCCESS||!ok)continue;
            const int score=(p.deviceType==VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU?300:
                p.deviceType==VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU?200:
                p.deviceType==VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU?100:0)+int(VK_API_VERSION_MINOR(p.apiVersion));
            if(score>best){best=score;result={device,p,i,q[i].timestampValidBits};}
            break;
        }
    }
    return result;
}
}

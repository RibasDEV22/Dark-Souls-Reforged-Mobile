#include "platform/windows/desktop_vulkan.h"
#include <algorithm>
#include <cstring>
#include <vector>

namespace dsr::desktop {
namespace {
constexpr wchar_t kWindowClass[] = L"DSRMDesktopSurface";
LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM w, LPARAM l) {
    // Lifetime belongs to VulkanHost. Keep the window alive until the Vulkan
    // surface has been destroyed; never close it from a background thread.
    if (message == WM_CLOSE) { ShowWindow(hwnd, SW_HIDE); return 0; }
    return DefWindowProcW(hwnd, message, w, l);
}
template<typename T>
T Resolve(PFN_vkGetInstanceProcAddr get, VkInstance instance, const char* name) {
    return reinterpret_cast<T>(get(instance, name));
}
}

VulkanHost::~VulkanHost() {
    if (surface_ && destroy_surface_) destroy_surface_(instance_, surface_, nullptr);
    if (instance_ && destroy_instance_) destroy_instance_(instance_, nullptr);
    if (window_) DestroyWindow(window_);
}

bool VulkanHost::Open(std::string& error) {
    if (instance_ || window_) { error = "Vulkan host already opened"; return false; }
    auto get = platform::vulkan::SystemGetInstanceProcAddr();
    if (!get) { error = "System Vulkan loader (vulkan-1.dll) is unavailable"; return false; }
    const auto version = Resolve<PFN_vkEnumerateInstanceVersion>(get, nullptr, "vkEnumerateInstanceVersion");
    if (version && version(&loader_version_) != VK_SUCCESS) loader_version_ = VK_API_VERSION_1_0;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpfnWndProc = WindowProc;
    wc.lpszClassName = kWindowClass;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        error = "Cannot register native desktop window"; return false;
    }
    // The foundation only inspects the surface. The real front end will show
    // this render window and own its message loop when RunGame is available.
    window_ = CreateWindowExW(0, kWindowClass, L"DSRM Desktop", WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 1280, 720, nullptr, nullptr, wc.hInstance, nullptr);
    if (!window_) { error = "Cannot create native Win32 window"; return false; }

    auto create = Resolve<PFN_vkCreateInstance>(get, nullptr, "vkCreateInstance");
    if (!create) { error = "Vulkan instance entry point unavailable"; return false; }
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName = "DSRM Desktop";
    app.apiVersion = std::min(loader_version_, uint32_t(VK_API_VERSION_1_3));
    const char* extensions[] = { VK_KHR_SURFACE_EXTENSION_NAME, platform::vulkan::SurfaceExtension() };
    VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ci.pApplicationInfo = &app;
    ci.enabledExtensionCount = 2;
    ci.ppEnabledExtensionNames = extensions;
    const VkResult result = create(&ci, nullptr, &instance_);
    if (result != VK_SUCCESS) { error = "vkCreateInstance failed: " + std::to_string(result); return false; }
    destroy_instance_ = Resolve<PFN_vkDestroyInstance>(get, instance_, "vkDestroyInstance");
    destroy_surface_ = Resolve<PFN_vkDestroySurfaceKHR>(get, instance_, "vkDestroySurfaceKHR");
    if (!destroy_instance_ || !destroy_surface_) { error = "Incomplete Vulkan surface dispatch"; return false; }
    const auto surface_result = platform::vulkan::CreateSurface(get, instance_, window_, &surface_);
    if (surface_result != VK_SUCCESS) {
        error = "Win32 surface failed: " + std::to_string(surface_result); return false;
    }

    auto devices = Resolve<PFN_vkEnumeratePhysicalDevices>(get, instance_, "vkEnumeratePhysicalDevices");
    auto props = Resolve<PFN_vkGetPhysicalDeviceProperties>(get, instance_, "vkGetPhysicalDeviceProperties");
    auto features = Resolve<PFN_vkGetPhysicalDeviceFeatures>(get, instance_, "vkGetPhysicalDeviceFeatures");
    auto queues = Resolve<PFN_vkGetPhysicalDeviceQueueFamilyProperties>(get, instance_, "vkGetPhysicalDeviceQueueFamilyProperties");
    auto present = Resolve<PFN_vkGetPhysicalDeviceSurfaceSupportKHR>(get, instance_, "vkGetPhysicalDeviceSurfaceSupportKHR");
    auto device_extensions = Resolve<PFN_vkEnumerateDeviceExtensionProperties>(get, instance_, "vkEnumerateDeviceExtensionProperties");
    if (!devices || !props || !features || !queues || !present || !device_extensions) {
        error = "Incomplete Vulkan device dispatch"; return false;
    }

    uint32_t count = 0;
    if (devices(instance_, &count, nullptr) != VK_SUCCESS || !count) {
        error = "No Vulkan physical devices"; return false;
    }
    std::vector<VkPhysicalDevice> found(count);
    if (devices(instance_, &count, found.data()) != VK_SUCCESS) {
        error = "Cannot enumerate Vulkan physical devices"; return false;
    }
    found.resize(count);
    int best = -1;
    for (const auto pd : found) {
        VkPhysicalDeviceProperties p{};
        props(pd, &p);
        if (p.apiVersion < VK_API_VERSION_1_1) continue;
        uint32_t ne = 0;
        if (device_extensions(pd, nullptr, &ne, nullptr) != VK_SUCCESS || !ne) continue;
        std::vector<VkExtensionProperties> exts(ne);
        if (device_extensions(pd, nullptr, &ne, exts.data()) != VK_SUCCESS) continue;
        exts.resize(ne);
        if (std::none_of(exts.begin(), exts.end(), [](const auto& e) {
                return strcmp(e.extensionName, VK_KHR_SWAPCHAIN_EXTENSION_NAME) == 0;
            })) continue;
        uint32_t nq = 0;
        queues(pd, &nq, nullptr);
        std::vector<VkQueueFamilyProperties> q(nq);
        queues(pd, &nq, q.data());
        for (uint32_t i = 0; i < nq; ++i) {
            VkBool32 support = VK_FALSE;
            if (!q[i].queueCount || !(q[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) ||
                present(pd, i, surface_, &support) != VK_SUCCESS || !support) continue;
            // The shared renderer currently uses one graphics/present queue.
            const int score = (p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 300 :
                p.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 200 :
                p.deviceType == VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU ? 100 : 0)
                + int(VK_API_VERSION_MINOR(p.apiVersion));
            if (score > best) {
                best = score;
                physical_ = pd;
                properties_ = p;
                queue_family_ = i;
                features(pd, &features_);
            }
            break;
        }
    }
    if (!physical_) { error = "No Vulkan 1.1+ GPU with swapchain and combined graphics/present queue"; return false; }
    return true;
}
} // namespace dsr::desktop

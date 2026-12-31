#include "platform/windows/desktop_vulkan.h"
#include "platform/vulkan_device_selection.h"
#include <algorithm>
#include <cstring>
#include <vector>

namespace dsr::desktop {
namespace {
constexpr wchar_t kWindowClass[] = L"DSRMDesktopSurface";
LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM w, LPARAM l) {
    // Lifetime belongs to VulkanHost. Keep the window alive until the Vulkan
    // surface has been destroyed; never close it from a background thread.
    if(message==WM_SETCURSOR && LOWORD(l)==HTCLIENT && GetPropW(hwnd,L"DSRMCaptured")){SetCursor(nullptr);return TRUE;}
    if(message==WM_DPICHANGED){
        const auto suggested=reinterpret_cast<const RECT*>(l);
        if(suggested){
            RECT rect=*suggested;
            const auto style=GetWindowLongPtrW(hwnd,GWL_STYLE);
            // Borderless output follows the complete physical monitor.
            if(style&WS_POPUP){
                MONITORINFO monitor{sizeof(monitor)};
                if(GetMonitorInfoW(MonitorFromRect(&rect,MONITOR_DEFAULTTONEAREST),&monitor))rect=monitor.rcMonitor;
            }
            SetWindowPos(hwnd,nullptr,rect.left,rect.top,rect.right-rect.left,rect.bottom-rect.top,SWP_NOZORDER|SWP_NOACTIVATE);
        }
        return 0;
    }
    if (message == WM_CLOSE) { PostQuitMessage(0); return 0; }
    return DefWindowProcW(hwnd, message, w, l);
}
template<typename T>
T Resolve(PFN_vkGetInstanceProcAddr get, VkInstance instance, const char* name) {
    return reinterpret_cast<T>(get(instance, name));
}
}

void VulkanHost::ReleaseProbe() {
    if (surface_ && destroy_surface_) destroy_surface_(instance_, surface_, nullptr);
    if (instance_ && destroy_instance_) destroy_instance_(instance_, nullptr);
    surface_=VK_NULL_HANDLE;instance_=VK_NULL_HANDLE;physical_=VK_NULL_HANDLE;
}
VulkanHost::~VulkanHost() {
    ReleaseProbe();
    if(window_)DestroyWindow(window_);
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

    const auto selected = platform::vulkan::PickPresentDevice(get, instance_, surface_);
    if (!selected.physical) { error = "No Vulkan 1.1+ GPU with compatible graphics/present queue"; return false; }
    physical_ = selected.physical;
    queue_family_ = selected.family;
    properties_ = selected.properties;
    auto features = Resolve<PFN_vkGetPhysicalDeviceFeatures>(get, instance_, "vkGetPhysicalDeviceFeatures");
    if (!features) { error = "Missing vkGetPhysicalDeviceFeatures"; return false; }
    features(physical_, &features_);
    return true;
}
} // namespace dsr::desktop

#pragma once
// Shared WSI boundary: loader, native surface and drawable size. No shader,
// texture, NVN command or swapchain rendering policy belongs in this header.
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#define VK_USE_PLATFORM_WIN32_KHR
#include <windows.h>
#elif defined(__ANDROID__)
#define VK_USE_PLATFORM_ANDROID_KHR
#include <android/native_window.h>
#include <dlfcn.h>
#else
#error "No native Vulkan surface adapter for this platform"
#endif
#ifndef VK_NO_PROTOTYPES
#define VK_NO_PROTOTYPES
#endif
#include <vulkan/vulkan.h>

namespace dsr::platform::vulkan {
inline constexpr const char* SurfaceExtension() {
#if defined(_WIN32)
    return VK_KHR_WIN32_SURFACE_EXTENSION_NAME;
#else
    return VK_KHR_ANDROID_SURFACE_EXTENSION_NAME;
#endif
}

// Lifetime is process-wide: all existing GPU recovery generations may still
// hold dispatch pointers. Windows explicitly loads the installed system loader.
inline PFN_vkGetInstanceProcAddr SystemGetInstanceProcAddr() {
#if defined(_WIN32)
    static HMODULE module = LoadLibraryExW(L"vulkan-1.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    return module ? reinterpret_cast<PFN_vkGetInstanceProcAddr>(
        GetProcAddress(module, "vkGetInstanceProcAddr")) : nullptr;
#else
    static void* module = dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
    return module ? reinterpret_cast<PFN_vkGetInstanceProcAddr>(
        dlsym(module, "vkGetInstanceProcAddr")) : nullptr;
#endif
}

inline VkResult CreateSurface(PFN_vkGetInstanceProcAddr get, VkInstance instance,
                              void* window, VkSurfaceKHR* out) {
    if (!out) return VK_ERROR_INITIALIZATION_FAILED;
    *out = VK_NULL_HANDLE;
    if (!get || !instance || !window) return VK_ERROR_INITIALIZATION_FAILED;
#if defined(_WIN32)
    const HWND hwnd = static_cast<HWND>(window);
    if (!IsWindow(hwnd)) return VK_ERROR_INITIALIZATION_FAILED;
    auto create = reinterpret_cast<PFN_vkCreateWin32SurfaceKHR>(
        get(instance, "vkCreateWin32SurfaceKHR"));
    if (!create) return VK_ERROR_EXTENSION_NOT_PRESENT;
    VkWin32SurfaceCreateInfoKHR info{VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR};
    info.hwnd = hwnd;
    info.hinstance = reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(hwnd, GWLP_HINSTANCE));
    return create(instance, &info, nullptr, out);
#else
    auto create = reinterpret_cast<PFN_vkCreateAndroidSurfaceKHR>(
        get(instance, "vkCreateAndroidSurfaceKHR"));
    if (!create) return VK_ERROR_EXTENSION_NOT_PRESENT;
    VkAndroidSurfaceCreateInfoKHR info{VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR};
    info.window = static_cast<ANativeWindow*>(window);
    return create(instance, &info, nullptr, out);
#endif
}

inline VkExtent2D DrawableExtent(void* window) {
    if (!window) return {0, 0};
#if defined(_WIN32)
    const HWND hwnd = static_cast<HWND>(window);
    RECT rect{};
    if (IsIconic(hwnd) || !GetClientRect(hwnd, &rect)) return {0, 0};
    return {rect.right > rect.left ? uint32_t(rect.right - rect.left) : 0u,
            rect.bottom > rect.top ? uint32_t(rect.bottom - rect.top) : 0u};
#else
    auto* native = static_cast<ANativeWindow*>(window);
    int w = ANativeWindow_getWidth(native), h = ANativeWindow_getHeight(native);
    return {w > 0 ? uint32_t(w) : 0u, h > 0 ? uint32_t(h) : 0u};
#endif
}
} // namespace dsr::platform::vulkan

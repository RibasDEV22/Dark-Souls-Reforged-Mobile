# Vesper Graphic Rendering — phase 5: exact BlueVK loader behavior

**Upstream pinned:** Google Filament v1.82.0  
**Status:** source-level loader path verified; no third-party source or binaries integrated.

## What the source actually does

The Android implementation in `libs/bluevk/src/BlueVKLinuxAndroid.cpp` opens the Vulkan library selected at Filament build time (normally `libvulkan.so`) and resolves `vkGetInstanceProcAddr` with `dlsym`.

The generated `libs/bluevk/src/BlueVK.cpp` then:

1. `bluevk::initialize()` calls `loadLibrary()`.
2. It assigns the resolved function to the global `bluevk::vkGetInstanceProcAddr`.
3. It loads the global Vulkan entry points.
4. Later, `bluevk::bindInstance(instance)` uses that same function pointer to load instance and device functions.

`VulkanPlatform::createDriver()` calls `bluevk::initialize()` before it reads and installs the supplied `VulkanSharedContext`; it then calls `bluevk::bindInstance(mImpl->mInstance)`.

This confirms the custom-driver concern precisely: DSRM's Vulkan backend can load its selected driver through its own `vkGetInstanceProcAddr`, while an unmodified Filament Android bundle initializes BlueVK from its build-time Vulkan library path. A shared-context handle does not automatically replace BlueVK's loader dispatch.

## Integration choices

### Official unmodified Android native bundle

Safe candidate only when DSRM's instance was created through the same system Vulkan loader that BlueVK loads. A custom-driver session must not pass its handles into this unmodified path unless loader compatibility has been proven on that driver.

### Pinned Filament source patch

For full custom-driver support, maintain a small, version-pinned BlueVK patch:

- Add an explicit loader-injection API, e.g. `setVulkanLoader(PFN_vkGetInstanceProcAddr)`.
- Make `bluevk::initialize()` preserve and use the injected function instead of calling `loadLibrary()` when one was supplied.
- Load all global, instance, and device entry points through that same injected dispatch.
- Reject null/incomplete dispatch and clear the override on Filament shutdown/device-generation changes.
- Have DSRM pass its exact `vkGetInstanceProcAddr` from the active Vulkan backend before Filament engine creation.

A setter that runs before `createDriver()` is not sufficient unless `initialize()` explicitly respects the injected pointer; current upstream `initialize()` overwrites it. The patch must be built into the Filament library. Do not assume the official prebuilt bundle exports the internal BlueVK global function pointer.

## Capability and queue implications

Even after loader injection, the shared-context path still needs the exact DSRM-enabled device extensions/features and the dedicated queue reservation from phase 3. Loader compatibility does not grant missing device features or cross-queue synchronization.

## Fail-closed policy

Until the source patch is built and validated:

- System Vulkan may proceed to an isolated Filament smoke test only after the prebuilt library ABI, loader and enabled-feature compatibility are verified.
- Custom-driver sessions remain on the original DSRM Vulkan renderer.
- If the selected GPU family does not expose a dedicated second graphics queue, Filament remains unavailable.
- Any Filament initialization or synchronization failure leaves all game rendering on the original Vulkan backend.

No game draw calls are routed to Filament in this phase.

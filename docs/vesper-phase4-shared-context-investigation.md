# Vesper Graphic Rendering — phase 4: Filament shared-context investigation

**Pinned upstream:** Filament v1.82.0  
**Status:** shared-context behavior inspected; no Filament binaries linked and no engine created.

## Exact shared-context contract

The v1.82.0 public header `filament/backend/include/backend/platforms/VulkanPlatform.h` defines `VulkanSharedContext` with:

- `VkInstance`, `VkPhysicalDevice`, and `VkDevice`;
- graphics queue-family index and graphics queue index;
- debug-utils, debug-marker, and multiview capability flags.

It does not receive a `VkQueue` handle directly. `VulkanPlatform::createDriver` uses the supplied indices to call `vkGetDeviceQueue`. Therefore, the DSRM reservation from phase 3 maps directly to this API: original DSRM renderer uses queue 0; Filament receives queue index 1 from the same family.

The platform's `terminate()` destroys the device and instance only when it owns the context. With `mSharedContext` set, Filament tears down its own resources but leaves the DSRM-owned `VkDevice` and `VkInstance` alive. DSRM must still keep those objects valid until Filament has fully shut down.

## Loader identity: custom-driver compatibility is not proven

The Android BlueVK implementation (`libs/bluevk/src/BlueVKLinuxAndroid.cpp`) opens `libvulkan.so` and obtains `vkGetInstanceProcAddr` from that module. DSRM can instead load a custom Vulkan library through AdrenoTools and create its instance through that library.

The shared-context path then calls `bluevk::bindInstance` using Filament's own loader entry point. If DSRM created the instance through a different Vulkan loader/driver module, passing its handles into the default BlueVK loader may be incompatible. This is a compatibility risk, not a confirmed failure on every custom driver.

**Integration rule:** do not initialize Filament against a custom-driver-created instance until both sides are proven to use the same compatible Vulkan dispatch path. The correct long-term solution is an explicit, version-pinned loader injection path in the Filament integration, or a tested restriction that keeps Filament disabled on custom-driver sessions. Do not silently switch a user's selected driver to the system driver.

## Enabled-extension and feature visibility

In shared-context mode, `VulkanPlatform::createDriver` deliberately skips its normal instance/device extension discovery and does not assume any extensions are enabled. The extension set passed to `queryAndSetDeviceFeatures` is therefore empty in this mode.

The result is conservative feature visibility: extension-specific feature structures such as dynamic rendering, extended dynamic state, color-write-enable, host-query-reset, and pipeline-binary capabilities are not populated through the usual extension-driven query path. Filament can fall back to older render-pass behavior, but it will not automatically inherit all enabled DSRM features merely because the underlying physical device supports them.

**Integration rule:** compare DSRM's exact enabled device-extension list and feature chain with Filament's optional paths. Either prove the conservative shared-context path is sufficient for the initial offscreen target, or maintain a pinned DSRM-specific Filament adapter that imports the enabled capabilities without attempting to create a second logical device. Never claim a capability based only on physical-device support; it must have been enabled on the shared logical device.

## Offscreen and synchronization direction

The v1.82.0 Vulkan platform has a headless swapchain path when a nonzero extent is provided. That gives the first test a route that does not need to own the game's Android surface:

1. Create Filament with the shared Vulkan context and a dedicated queue index.
2. Render a tiny test scene to a Filament-owned offscreen target.
3. Complete Filament work and make the output visible to DSRM through an explicit synchronization boundary.
4. Verify shutdown and GPU-device recovery before exposing any game render domain to Filament.

Both queues are in the same graphics family, so a queue-family ownership transfer is not expected for same-family resources; execution and memory visibility between the two queues still require explicit synchronization. A queue index reservation alone does not provide that synchronization.

The first milestone must not sample or rewrite arbitrary game render targets. Begin with an isolated offscreen texture and a known presentation/copy path. Only after its lifetime, layouts, format support, and cross-queue synchronization are verified should a controlled world domain be considered.

## Remaining gating work

- Verify the official Android native bundle archive layout, ARM64 libraries, headers, transitive dependencies, API level, and C++ runtime compatibility. Its published checksum is recorded in phase 3; the bundle has not yet been downloaded or inspected.
- Decide whether the integration will use official prebuilt Filament with a proven compatible loader/capability path, or a pinned source build with DSRM-specific adapter changes.
- Negotiate the exact enabled extension/feature set before Filament initialization.
- Add a lifetime-bound context adapter and an offscreen smoke test.
- Validate at least system Vulkan on Xclipse, Mali, and Adreno; custom-driver sessions must remain on the original renderer until loader identity is solved.
- Preserve the original Vulkan renderer as the active owner and fail closed on any Filament setup or synchronization failure.

## Current behavior

The Vesper setting remains experimental and disabled by default. Phase 3 only reserves a second queue when the selected graphics family exposes one and Vesper is requested. All Dark Souls game rendering remains on the original DSRM Vulkan backend.

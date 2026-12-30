# Vesper Graphic Rendering — Phase 2 integration investigation

**Status:** API and lifecycle investigation complete; no Filament runtime is linked yet.

## Confirmed Filament API

The pinned investigation target is the official Filament **v1.82.0** release. Its native Vulkan backend exposes `backend::VulkanPlatform::VulkanSharedContext`, passed through `Engine::Builder::sharedContext(void*)`.

The shared-context structure contains:

- `VkInstance`
- `VkPhysicalDevice`
- `VkDevice`
- graphics queue-family index
- graphics queue index
- debug-utils, debug-marker, and multiview capability flags

The context is non-owning from the integration's perspective: DSRM must keep the Vulkan objects alive for the full Filament engine lifetime. Filament's platform header explicitly says the client normally allocates an additional graphics queue for Filament. If the device exposes only one graphics queue, the client must prevent concurrent access to that queue.

## DSRM constraints confirmed in main

The current `VulkanBackend`:

1. Creates and owns its Vulkan instance, physical device, logical device, graphics queue and swapchain.
2. Chooses the first graphics-capable queue family.
3. Creates the logical device with `queueCount = 1`.
4. Retrieves queue index 0 and records/submits its own command buffers.
5. Does not currently expose a public Vulkan context snapshot or a queue-ownership/synchronization contract to another renderer.

Therefore, simply constructing `VulkanSharedContext` with the current handles would be unsafe: Filament and DSRM could submit concurrently to the same queue. The next native change must negotiate a second queue at device creation when the selected family supports it, reserve a stable queue index for Filament, and keep the original DSRM queue private. Devices that cannot provide a second queue must remain on the original renderer until a proven external-serialization design exists.

## Device feature and extension negotiation

Filament is not just a consumer of the handles. Its Vulkan backend needs a compatible set of device extensions and feature bits enabled at `vkCreateDevice` time. Vulkan does not allow enabling additional device extensions or features after the logical device has been created.

Before sharing the device, compare the exact requirements of the pinned Filament revision with DSRM's existing device-extension and feature chains. Merge only supported requirements, preserve DSRM's existing optional paths, and fail closed to the original renderer if a required capability is absent. Do not silently create a second logical device.

## Build compatibility

The DSRM Android Gradle configuration currently pins NDK **26.1.10909125**. Filament's current build guide requires Android NDK **29 or higher**, so using the current Filament source build unchanged would create a toolchain mismatch. The integration must either:

- deliberately migrate and validate the DSRM Android toolchain to a compatible NDK, or
- select and pin a Filament release whose supported toolchain matches the project's supported build environment.

Do not add an unpinned `main` dependency or fetch prebuilt binaries without a reproducible version, ABI, license and checksum policy.

## Safe implementation sequence

1. Pin the exact Filament tag/commit and record its license and build requirements.
2. Resolve the NDK/toolchain strategy before changing Gradle or CI.
3. Add queue-family capability detection and a second queue only when available.
4. Merge Filament's required Vulkan extensions/features into the one DSRM logical-device creation path.
5. Expose a lifetime-bound shared-context adapter using the exact pinned Filament header; do not duplicate the struct layout.
6. Initialize Filament in an isolated offscreen test path, with its own queue and explicit completion synchronization.
7. Validate device loss, surface recreation, shutdown order, and GPU-driver compatibility.
8. Only after those tests pass, begin transferring a controlled render domain. No Dark Souls world draw is routed in this phase.

## Current behavior

The Vesper setting remains experimental and disabled by default. All game rendering remains on the original Vulkan backend. This investigation does not claim that Filament is linked, initialized, or rendering game content.

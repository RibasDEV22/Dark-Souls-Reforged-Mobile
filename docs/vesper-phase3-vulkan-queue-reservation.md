# Vesper Graphic Rendering — phase 3: Vulkan queue reservation

**Status:** dedicated-queue reservation is implemented; Filament is still not linked or initialized.

## What changed

When the Vesper setting is disabled, DSRM continues creating exactly one queue in the selected graphics family and retrieves queue index 0 as before.

When Vesper is requested:

- DSRM queries the selected graphics family's real `queueCount`.
- If the family exposes at least two queues, the logical device is created with exactly two queues. DSRM retains queue index 0 and reserves queue index 1 for the future Filament backend.
- If only one queue is available, DSRM requests only queue 0 and logs that Vesper cannot initialize its dedicated queue. There is no attempt to share queue 0.
- The reserved queue handle and index are cleared when the Vulkan device is destroyed, so a GPU recovery cannot retain a handle from the previous device generation.

The policy is Vulkan-header-independent and has host tests for disabled, single-queue, multi-queue, and zero-queue cases.

## Build artifact investigation

The official Filament v1.82.0 release publishes an Android native bundle (`filament-v1.82.0-android-native.tgz`, 99.6 MB; SHA-256 `21104c2071ac7f1261d247d162ad1f350cb7e298a24c725c0ecbac640093315e`) as well as Android AAR artifacts. This gives DSRM a candidate prebuilt-library route; the AAR is not a substitute for verifying the C++ native bundle.

Filament's current source-build guide requires NDK 29 or newer. That requirement applies to building Filament from source; it does not by itself prove that DSRM must upgrade its NDK to link a prebuilt Android native bundle. Before adopting the bundle, verify its archive layout, public headers, exact ARM64 libraries and transitive dependencies, minimum Android API, C++ runtime/ABI compatibility, and Vulkan backend support against the DSRM toolchain. The native bundle is not yet vendored, downloaded by CI, or linked.

## Validation boundary

This phase reserves a second queue but does not pass a shared context to Filament. Device-extension and feature negotiation, exact `VulkanSharedContext` construction, Filament engine lifetime, offscreen initialization, and GPU synchronization remain future work. All game draws and presentation continue through the original Vulkan renderer.

The setting remains experimental and disabled by default. A successful reservation log is not evidence that Filament is rendering.

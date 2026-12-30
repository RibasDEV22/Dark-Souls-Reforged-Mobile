# Vesper Graphic Rendering — phase 6: Vulkan context bridge

**Status:** DSRM-side snapshot API implemented; no Filament engine or game draws are connected.

## Bridge

Backend::GetVulkanContextSnapshot exposes a Vulkan context only when the active
backend has a live instance, physical device, logical device, original graphics
queue, and the dedicated Vesper queue. It also exposes the active
vkGetInstanceProcAddr, queue-family/index information, whether a custom driver
was selected, and the backend's device-generation number.

The snapshot uses opaque handles so backend.h remains usable by null-backend
and host-test targets without importing Vulkan headers. The Vulkan implementation
fills it while holding the same backend mutex used by Execute, Present, and
Abandon; RecoveringBackend forwards the request to its current renderer.

## Lifetime boundary

This is a **non-owning snapshot**, not a device-lifetime lease. Its handles are
valid only while the reported device generation remains active. The API returns
false if the dedicated queue is unavailable or any required handle/loader entry
is missing.

A future persistent Filament engine must be explicitly shut down before DSRM
destroys or replaces the shared VkDevice. That teardown/invalidation handshake
is intentionally not implied by this snapshot API and must be implemented and
tested before Filament is allowed to retain these handles. Until then, all game
rendering remains on the original Vulkan backend.

## Tests

Host-side tests cover empty/incomplete snapshots and a fully populated snapshot.
They do not create a Vulkan device, initialize Filament, validate a real driver,
or prove synchronization between two queues.

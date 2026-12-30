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

A future persistent Filament engine must register a shutdown callback with
SetVulkanContextShutdownCallback using the exact device_generation from its
snapshot. During GPU recovery, DSRM invokes that callback synchronously before
ReleaseGpu. The callback must terminate Filament and release all references to
the shared VkDevice, returning true only after teardown is complete. It must
not call back into Backend because the backend mutex is held during recovery.

If the callback returns false, DSRM deliberately preserves (leaks) the old
device and its associated resources rather than destroying handles that Filament
may still use. A new renderer generation requires a fresh snapshot and callback
registration. This conservative failure path is preferable to use-after-free.

The callback handshake is only a lifecycle boundary; it does not provide
cross-queue synchronization or prove that a Filament engine can be initialized.
Until the Filament implementation registers and validates this callback, all
game rendering remains on the original Vulkan backend.

## Tests

Host-side tests cover empty/incomplete snapshots and a fully populated snapshot.
They do not create a Vulkan device, initialize Filament, validate a real driver,
or prove synchronization between two queues.

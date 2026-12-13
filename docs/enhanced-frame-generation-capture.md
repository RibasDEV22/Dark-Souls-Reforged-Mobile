# Enhanced Frame Generation — module 1: real-frame capture
The existing experimental Native Frame Generation switch remains the only
activation path. No new graphics setting or Unity/URP pipeline is needed.
The Android NVN/Vulkan backend is the owner of GPU resources; its existing
pre-HUD capture, color history copy, depth verifier and ordered queue remain
the data path. No new Vulkan extensions, GPU allocations, readbacks or passes
are required for this module.

## Contract
- Only consecutive real frames with matching extent, VkFormat, HUD lineage and
  monotonic 4–100 ms cadence form a pair. Failed copies do not publish history.
- Resize, device/swapchain reset, pause/movie, ambiguous HUD and overload
  invalidate the pair. A new real image warms the history before synthesis.
- The existing depth verifier is used for the current frame, when a nearest
  depth sampler is available. The history records its availability, not a
  retained depth handle or previous depth pixels.
- Camera sampling is enabled for FG on the known 1.0.0 layout even with motion
  blur off. Only a same-guest-frame sample is attached to its present record.
  Rotation-only NDC reprojection is available as a CPU reference/seed; it is
  deliberately not passed to the legacy optical-flow shader. Translation,
  object motion, previous depth storage and pixel-space Y convention require
  their actual consumers and validation. No native motion buffer is asserted.
- The existing interpolation and presentation remain unchanged apart from
  rejecting invalid history. Camera compatibility is a diagnostic, not proof
  of correct per-object motion or a scene cut.
- The next module can consume the pair while the current and previous color
  images are still alive, before recording the history update. No added copy
  of previous depth until a depth consumer is integrated; this saves bandwidth.

## Verification
The host capture test is part of the Android build workflow. GPU execution,
camera sign/orientation and actual presentation need device validation. Use
the existing FG switch, fixed 30 fps and a 60 Hz-compatible display mode.
Compare with FG disabled, motion blur off/on, menus, loading, resize and
resuming. Do not claim performance or universal support from CPU tests alone.

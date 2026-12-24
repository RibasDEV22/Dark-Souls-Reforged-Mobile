# Vulkan and CPU optimization

Development has targeted shared pipeline caches, framebuffer reuse, redundant binding reduction, submission waits, occlusion query management, texture decoding, texture worker scheduling and memory cache efficiency. These changes aim to reduce CPU overhead, GPU stalls and allocation pressure while preserving correct rendering.

Adaptive output can reduce presentation cost during sustained GPU pressure and restore quality when headroom returns. Compatible hardware may use reduced shading rates for eligible geometry while protecting transparent surfaces, UI and sensitive passes. Frame caps, presentation modes and thermal-aware settings help stabilize delivery. No optimization guarantees identical gains on every device.

### Adaptive output and thermal management

Adaptive output can reduce presentation resolution and bypass selected presentation filters during sustained GPU pressure, then restore quality after a longer period of headroom. It does not resize internal game buffers during play. Compatible hardware shading-rate support can reduce shading frequency for opaque world geometry while excluding HUD, transparent, alpha-tested and depth-only draws.

Optional thermal control responds to Android thermal status by limiting the real-frame cap, bounded by the user's selected cap. Supported Android versions may additionally expose thermal forecasting. Refresh-grid pacing is used only at compatible display/FPS ratios; ordinary deadline pacing remains available. Low-latency presentation requests a smaller swapchain where supported.

### Live versus restart-required settings

Supported presentation and post-processing settings can be applied at frame boundaries. Changes to internal resolution, shadow-map resources, GPU drivers and initialization-only memory policies can require restarting. First use of a new shader variant can still cause compilation work. A live setting is not evidence that every game version or driver supports its underlying feature.

---

This article documents the development architecture, not a guarantee of public release availability.

[Full source guide](../graphics-performance.md) · [Technology index](README.md)

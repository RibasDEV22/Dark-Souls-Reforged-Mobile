# Enhanced Temporal Core

Dark Souls: Reforged Mobile — development technology reference.

A shared temporal foundation for rendering consumers, currently used by Enhanced Frame Generation. It separates real-frame capture, camera metadata, optical-flow conventions, profiling and intermediate-product readiness from consumer-specific scheduling.

Only real frames enter the history. Generated frames do not feed back into it. Consecutive compatible frame pairs can reuse previous luminance data; gaps, geometry changes, HUD changes and failures invalidate reuse. The documented cached path reduces nominal source reads from eight to five per luminance pixel, at the cost of an additional reusable target. This is an operation-count estimate, not a benchmark.

The Vulkan backend owns images and synchronization. CPU-side readiness does not imply GPU completion. Future ESR temporal integration must use compatible source geometry and history. This module alone does not implement ESR accumulation, previous-depth history, native object motion or jitter correction. Android quality, latency and performance validation remains necessary.

[Technology index](README.md) · [Graphics guide](../graphics-performance.md)

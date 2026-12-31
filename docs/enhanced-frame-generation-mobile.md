# EFG module 5 — mobile optimization
Optional per-slot timestamp queries measure luminance, flow (including
validation and fallback), reconstruction (including scene analysis), HUD
and history copy. Each range is recorded in the original command buffer.
Query results are collected only after the existing slot fence; no WAIT_BIT,
new GPU idle, or per-frame allocation. Timestamp deltas respect the graphics
queue family's valid bit count. Bottom-of-pipe intervals are ordered GPU
elapsed estimates, not isolated shader execution durations; unrelated
transition and pipeline overlap can influence them.

Adaptive budget uses real cadence, total GPU frame time and new completed
EFG samples (EMA). Eight bad observations lower quality; 45 good ones recover.
Divisors 8/12/16 retain the existing reverse-flow rules; overload suspends
interpolation, with recovery based on real-frame cadence and GPU time.
The cost thresholds (5/4/3 ms) are initial tunables, not measured targets.
Cost estimates are reset on suspension, disable and quality changes.

Shader optimizations: monotonic partial-SAD rejection preserves winner and
second-best comparisons, avoids fetching remaining patch taps when the
candidate cannot improve either. Flat/static conservative early rejection
remains. Eco mode uses three fine refinement steps instead of four and
omits expensive neighbor hole repair; high profiles preserve those paths.
Cut pixels avoid loading the previous color. Invalid warp endpoints reuse
real samples rather than issuing clamped color fetches. Intermediate
precision remains FP32 for UV and motion; mediump for photometric costs.
Scratch allocations are reused, including reverse buffer in low mode to
avoid repeated allocator churn. No dedicated FP16 arithmetic is required.

The previous modules compiled successfully before this change. Host policy
tests and shader compilation run in CI. GPU cost/quality gains and thermal
behavior are not established until measured on devices.

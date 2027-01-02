# EFG module 4 — bounded presentation
Fixes the module 3 GLSL build failure (reserved identifier flat).
The existing 30 Hz real / 60 Hz output policy remains. Optional
VK_GOOGLE_display_timing is enabled at device creation if advertised.
On FIFO swapchains with FG enabled the recorder requests earliest monotonic
presentation times for generated/real pairs. It uses Android Choreographer
refresh observations if fresh and integral-compatible; otherwise nominal
60 Hz. This is a desired time, not proof of physical display cadence.
Without the extension the existing FIFO path remains active.

An intermediate older than 20 ms in the recorder queue is skipped before
acquiring an image. Its acquire waits at most 2 ms, unlike the real image.
On timeout/not-ready the slot's already-recorded commands still submit
without swapchain semaphores; the next real job remains ordered. No acquired
image is abandoned, no queue-idle/sleep is added per frame, no new threads
beyond the existing Choreographer clock. Real jobs are not intentionally
discarded for timing. A late real image is presented without a future target.
The scheduler resets on dropped pairs, unpaired real frames, swapchain
destruction and disabled timing. Timing IDs are per swapchain.

Logs distinguish accepted real present requests, intermediate requests
(including GPU-side scene holds), deadline drops and acquire drops. These
are queue-present results, NOT display scanout FPS. Exact GPU-side scene
hold classification and actual scanout measurements remain future work;
no CPU/GPU readback is introduced. Host tests cover deadlines, cadence,
refresh compatibility and fallback. Hardware/device validation is required
for WSI extension behavior and latency.

# Enhanced Temporal Core — module 7
Shared renderer-independent contracts now live under enhanced_temporal:
capture (real history, camera), flow_policy (source-pixel convention and
grid geometry), profile (timestamp conversion and EMA), core (pair-scoped
producer readiness and ping-pong luma lineage). Old EFG headers are narrow
compatibility aliases; EFG scheduler, presets and overload policy remain
consumer-specific. The Vulkan backend is the sole image owner.

The active EFG path uses Core::Begin, PublishLuma, PublishFlow, PublishScene
and Finish. A product is valid only during the real-pair transaction and
after its producer is queued. Finish(true) is called only after the real
history copy records successfully. No generated image feeds this history.
Reset clears all metadata and cache lineage; queue lifetime still belongs
to the Vulkan renderer. No cross-queue synchronization or GPU completion
is implied by these CPU flags.

Packed RG luma uses two reusable quarter-size targets. When a consecutive
pair has an exact cached previous frame, the previous luminance is fetched
from the prior target's red channel instead of four full-resolution color
samples. The current luminance still uses four samples. First pair, gaps,
HUD lineage or geometry changes, failure and reset take the full path.
The shader writes the other image, never samples the current output.
Nominal per-luma-pixel source reads go from eight to five in the cached path;
the extra RG8 target is 112.5 KiB at 1280x720, excluding driver alignment.
This is a fetch-count estimate, not measured performance.

ESR is not implemented or activated by this change. Its future temporal
consumer must run on a compatible real source domain before Finish, use
the same ordered queue, and validate resolution/format/HUD lineage; an
upscale operating on a different source resolution needs a separate Core.
Current depth is only verified availability; no previous depth pixels,
native object motion, jitter correction or ESR accumulation are claimed.

The concurrent V1.19 commit cb5be1e fixes the 4x scheduler horizon and
validates phase order. This module preserves that fix without modification.
Host tests cover cache lineage, producer ordering and invalidation.
GPU quality, latency and performance require Android device testing.

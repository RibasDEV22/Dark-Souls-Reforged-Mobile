# Enhanced Performance Engine (EPE)

## Purpose

EPE is a shared, allocation-free policy for optional background rendering work
and bounded host-side GPU submission. It does not replace the safety rules or
correctness policies owned by the existing renderer subsystems.

EPE quotas apply to speculative geometry prehashing and to the optional
background completion of large BC-to-ETC2/ASTC texture conversions. Geometry
hashes are only hints for deciding whether an existing GPU copy can be reused;
they never authorize a draw to be omitted. If a prehash is unavailable, late,
invalidated by a guest write, or over budget, the renderer keeps its existing
exact validation path.

Texture uploads required by a draw remain demand-driven. When the background
conversion budget is exhausted, the existing full foreground conversion path
is retained; EPE does not omit or postpone a required texture upload.

## GPU submission scheduling

The Enhanced GPU Scheduler applies a tier-specific ceiling to outstanding host
render-thread tasks (queued plus the task currently executing):

| Tier | Maximum outstanding command-list tasks |
|---|---:|
| Normal | 96 |
| Elevated | 64 |
| High | 32 |
| Critical | 16 |

When the ceiling is reached, the submitting thread waits for the render thread
to complete work before admitting more. The queue remains FIFO: accepted
command lists are never dropped, merged, or reordered. The scheduler does not
insert `vkQueueWaitIdle`, alter GPU synchronization semantics, or reprioritize
commands inside a list. The limits are initial safety caps, not benchmark-tuned
values. Runtime diagnostics report pending depth, high-water mark, number of
backpressure events, and cumulative producer wait time.

## Existing systems EPE coordinates

- **Vesper Shader Engine:** already persists translated SPIR-V, records known
  source variants, restores compatible modules, and replays normalized pipeline
  recipes. EPE must not duplicate its journals or delay shader modules needed by
  a current draw.
- **Geometry Manager:** already uses a segmented GPU buffer, bounded streaming
  fallback, incremental stale-entry thinning, write-watch validation and
  background range hashing. EPE budgets only the speculative prehash queue;
  it does not resize or evict GPU resources in flight.
- **Enhanced Occlusion:** already has its own temporal evidence, mobile pressure
  governor, query limits and fail-open safeguards. EPE may add a future outer
  admission cap, but may never authorize an occlusion skip.
- **Enhanced Frame Generation / ESR:** retain their own cadence, recovery,
  quality and resource-validity gates. EPE does not override them.

## Telemetry and tiers

EPE consumes measured GPU frame time relative to the active real-frame target,
plus the existing Android thermal ceiling and RAM-headroom budget. Unavailable
GPU timing is treated as missing data rather than fabricated zero-cost work. When
no fresh frame-time sample is available, EPE holds its current tier unless a
critical external thermal or memory signal requires escalation.
CPU frame-time integration remains a separate follow-up until a fresh,
always-available renderer-thread sample can be supplied.

| Tier | Behavior |
|---|---|
| Normal | 512 geometry ranges / 2 MiB; up to 3 texture conversions / 72 MiB pending. |
| Elevated | 256 ranges / 1 MiB; up to 2 conversions / 48 MiB pending. |
| High | 64 ranges / 256 KiB; up to 1 conversion / 24 MiB pending. |
| Critical | Disable speculative geometry prehash and background texture conversion. Demand uploads still use the original foreground path. |

Escalation uses consecutive pressure samples; recovery steps down gradually.
Critical thermal or memory signals are immediate. The EPE policy itself
performs no GPU waits, OS calls, allocations or synchronization. Its separate
queue adapter may apply condition-variable backpressure to the submitting
thread only when the host render queue reaches its configured ceiling; this is
not a GPU-idle wait.

## Integration invariants

1. EPE quotas apply only to optional background work.
2. Required shader translation, texture upload, geometry copy and current-frame
   draws are never deferred by EPE.
3. A budget rejection falls back to the renderer's existing path.
4. Guest writes invalidate relevant speculative geometry evidence exactly as
   before.
5. No geometry buffer is resized, destroyed or reused before its GPU fence.
6. Per-subsystem limits remain authoritative; EPE can only make admission more
   conservative.
7. GPU submission backpressure is lossless and preserves the original FIFO order.
8. Quotas and queue depths are initial safety caps, not measured performance claims.

## Rollout

### Completed foundation
- Deterministic, fixed-size EPE pressure policy and host tests.
- Geometry prehash admission (range count, bytes and preparation-time limits).
- Background BC texture conversion admission (outstanding jobs/bytes and
  per-frame staging-copy time), retaining the existing foreground fallback.
- Adaptive FIFO render-queue depth with producer backpressure and runtime counters.
- Existing Vesper shader persistence and segmented geometry cache reused rather
  than reimplemented.

### Next integrations
- Predictive texture prefetch, while preserving demand uploads and per-level
  LRU/disk-cache behavior.
- Predictive pipeline warmup admission, without delaying first-use compilation
  or changing current fallback paths.
- A conservative EPE ceiling for cold Enhanced Occlusion discovery; current-frame
  queries and existing temporal evidence remain governed by Enhanced Occlusion.

## Validation

Run the host regression suite, then A/B identical scenes and camera paths with
EPE enabled and forced to each tier. Compare render-thread time, GPU time,
prehash bytes and hit rate, 1% low, p95/p99 frame time, RSS and thermals. Use the
Native Render Profiler for corresponding captures. A reduction in speculative
work is not, by itself, proof of higher FPS or lower stutter.

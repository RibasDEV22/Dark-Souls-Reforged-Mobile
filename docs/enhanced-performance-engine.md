# Enhanced Performance Engine (EPE)

## Purpose

EPE is the shared admission controller for optional background work in the
native renderer. It coordinates budgets; it does not replace the correctness
rules already owned by Enhanced Occlusion, Enhanced Frame Generation,
Enhanced Rendering, or Android performance adapters.

The first implementation is a deterministic, allocation-free policy in
`src/hle/nvn/enhanced_performance/engine.h`. It consumes normalized CPU/GPU
frame-time pressure plus thermal and memory pressure from existing platform
and renderer telemetry. It returns per-frame job, time, and byte limits for
five background workloads:

- Shader precompile (not a shader required by the current visible draw).
- Incremental geometry maintenance.
- Texture prefetch/transcoding (not a texture upload required by the current draw).
- Predictive pipeline warmup.
- Cold occlusion discovery (not validation of an already-admitted draw).

## Safety invariants

1. Work required to render the current frame is never deferred by EPE.
2. Unknown, missing, or stale telemetry does not invent pressure or mutate the
   current tier.
3. Pressure escalation takes at most two consecutive samples; critical thermal
   or memory pressure is immediate.
4. Recovery is hysteretic: one tier down per 90 consecutive calm frames.
5. The policy uses fixed-size data and performs no allocation, waiting, GPU
   synchronization, or OS calls.
6. Initial quotas are conservative admission caps, not claims of measured FPS
   improvement. Device profiling must tune them.

## Pressure tiers

| Tier | Behavior |
|---|---|
| Normal | All background workloads may use their baseline quotas. |
| Elevated | Reduce job, byte, and time budgets. |
| High | Pause geometry cleanup, texture prefetch, and pipeline warmup; retain tiny shader/visibility budgets. |
| Critical | Stop optional background work until pressure recovers. |

## Rollout plan

### Phase 1 — shared governor (this change)
- Add the pure EPE policy and deterministic host tests.
- Keep all existing subsystem-specific safety checks in place.
- No renderer behavior changes until a caller supplies trustworthy telemetry
  and consumes the returned quotas.

### Phase 2 — Enhanced Shader Cache
- Persist translated SPIR-V using a key covering source bytes, every
  translation option, translator/cache schema version, and relevant renderer
  compatibility identity.
- Validate lengths, checksums, stage, and SPIR-V structure before reuse.
- Write snapshots off the render thread; invalid or unavailable cache entries
  fall back to normal translation.
- Keep demanded translations synchronous until a correct async handoff exists.

### Phase 3 — Enhanced Geometry Manager
- Incremental, byte-bounded eviction and cleanup.
- Reuse existing exact-content/write-watch validation; never use stale or
  sparse hashes to authorize geometry omission.
- Keep guest-visible resources alive until their actual GPU use retires.

### Phase 4 — Enhanced Frame Pacing and GPU scheduler
- Coordinate existing presentation deadlines with measured queue latency.
- Prioritize demanded work, then upload/transcode jobs, and only then predictive
  or speculative work.
- No queue-idle waits, per-frame sleeps, or extra blocking fences.

### Phase 5 — Enhanced Texture Streaming
- Separate demand uploads from prefetch; prefetch uses EPE budgets.
- Per-texture-level eviction with GPU lifetime tracking and bounded queues.
- Preserve current fallback behavior for cache misses and unsupported formats.

### Phase 6 — Enhanced Hi-Z visibility
- Continue the existing temporal Enhanced Occlusion path as the correctness
  fallback.
- Runtime Hi-Z requires verified current-frame depth lineage, independently
  validated projected bounds, correct forward/reverse-Z reduction, and
  synchronization compatible with tile-local render passes.
- Diagnostic Hi-Z data alone must never authorize a draw skip.

## Validation

Each phase requires host regression tests and A/B device captures using the
Native Render Profiler. Compare identical scenes, camera paths, resolution,
driver, and thermal state. Report CPU/GPU frame time, 1% low, stalls, and
background queue work separately. A reduction in scheduled work is not, by
itself, proof of higher FPS or lower stutter.

# Enhanced Texture Streaming — EPE integration

## Scope

This phase does not introduce a new texture residency system or replace the
existing BC texture conversion, RAM LRU, or disk cache. It coordinates the
existing large-texture path that creates a quick preview on the render path and
finishes the full BC-to-ETC2/ASTC conversion on the background worker.

## Admission policy

The Enhanced Performance Engine controls three limits:

- Pending conversion count, including queued, actively converting and completed
  results awaiting upload.
- Total reserved memory for compressed input copies plus full-quality output.
- Per-frame time spent allocating and copying those inputs into the background
  job.

Per-conversion size remains capped at 24 MiB. EPE's pending budget is:

| EPE tier | Pending conversions | Total pending bytes | Staging-copy budget |
|---|---:|---:|---:|
| Normal | 3 | 72 MiB | 6 ms |
| Elevated | 2 | 48 MiB | 3 ms |
| High | 1 | 24 MiB | 1.5 ms |
| Critical | 0 | 0 MiB | 0 ms |

These are conservative admission ceilings, not measured optimal values.
The pending byte reservation is held until the result is uploaded or dropped,
so the worker and completed-result queue are included in memory accounting.

## Correctness and fallback

1. Texture data required by the current guest upload is never discarded.
2. A denied background admission uses the existing full foreground conversion
   path instead of publishing a quick preview that has no completion job.
3. The original 24 MiB per-conversion limit remains in force.
4. Existing image serial and upload-generation checks still reject stale results.
5. CPU texture LRU and persistent texture disk-cache formats are unchanged.
6. EPE does not evict Vulkan images or alter GPU resource lifetime.
7. GPU recovery clears queued/completed conversions and retains accounting for
   the one worker job, if one is still active.

## Diagnostics

The renderer reports admitted background conversions, budget/queue fallbacks,
staging-copy time and current pending bytes. Existing diagnostics continue to
report conversion time, texture RAM-cache hits and disk-cache hits.

## Validation required

- Build Android and host targets with the EPE test suite enabled.
- Exercise Normal/Elevated/High/Critical transitions and missing GPU timing.
- Load large BC textures repeatedly and compare quick-preview/full-conversion
  behavior with the previous path.
- Verify image upload generations still discard stale background completions.
- Compare RSS, CPU render time, conversion time, p95/p99 frame time and thermal
  behavior on Xclipse, Adreno and Mali. Do not claim a performance gain until
  these device comparisons are complete.

# Vesper Shader Engine — phase 1

The shared Vulkan backend now learns successful Maxwell-to-SPIR-V translations,
including existing Vesper Water, Reforged Shadows and Phantom variants. The
existing per-driver Vulkan pipeline cache remains in use; VSE adds a separate
module journal beside it (`.vse`).

## Startup and runtime

- On Vulkan-device initialization VSE checks the bounded journal, then creates the
  known shader modules before the backend reports the device ready. Android shows
  the actual number of processed variants during longer warmups.
- On an empty cache the original on-demand translation path remains available; the
  first session learns as the game renders. The overlay is not shown just to fill time.
- On a cache miss, successful translations are optimized and registered. Writes
  are performed by a bounded worker, never by synchronous filesystem work on the
  render thread. The journal is limited to 32 MiB and 1024 entries; the pending
  queue is limited to 4 MiB. A full cache does not prevent gameplay.
- Journal identity includes the VSE format/compiler version, matching app build
  and the existing full GPU/driver/pipeline-cache UUID path. Variant keys include
  the existing shader hash, translator options and graphics patch versions.
- Bad journal records, truncated writes and stale builds are discarded. If a
  cached module is rejected it is not inserted into the renderer's shader map;
  the original translator can handle it on demand.
- First conservative optimizer: removes optional SPIR-V debug/source/line and
  no-op instructions. It does not relax floating-point precision or change shader
  interfaces. The original translation is retried if an optimized module is rejected.

## Scope and next work

This phase does **not** extract every shader from the installed game archives, or
pre-create every graphics pipeline. Shader module creation is not identical to
GPU machine-code compilation; Vulkan drivers may defer compilation until pipeline
creation. The existing async pipeline compiler and driver cache handle that path.

Next phases: archive discovery with accurate entry/variant metadata, durable
pipeline recipes with render-pass and layout compatibility, independently versioned
patch registry, GPU-specific safe optimization passes with measured output and
performance, and cache eviction/incremental invalidation. Android UI and Vulkan
driver execution still require device validation. Desktop shares the native
module journal/warmup; its dedicated progress screen is not part of phase 1.

Standalone verification: build `tests/vesper_shader_tests.cpp` with C++20,
`-Isrc -pthread` and pass a disposable journal path.

# Vesper Shader Engine — phase 2

VSE runs inside the shared Vulkan backend. The native driver cache stays in
place; the engine adds separate journals for translated shader modules (.vse)
and real graphics pipeline recipes (.vse-pipelines).

## Startup and runtime

- On Vulkan-device initialization VSE checks the bounded module journal, then
  creates the known shader modules before the backend reports the device ready.
- Phase 2 reads recipes from successful graphics pipeline compilations. Each
  recipe contains both exact shader variant keys, normalized vertex bindings
  and attributes, topology, rasterization, depth/stencil, blend, attachment
  formats and render-pass/dynamic-state compatibility. No Vulkan handles,
  raw C++ struct padding, or game pointers are persisted.
- The engine reconstructs the resource layouts from shader reflection and calls
  the existing vkCreateGraphicsPipelines compiler, retaining the successfully
  created live handles. When a draw requests the same normalized recipe, its
  pipeline handle transfers to the renderer's ordinary cache without another
  vkCreateGraphicsPipelines call. Startup and reuse totals appear in logs.
- Both dynamic rendering and compatible render passes can be replayed. Only
  core Vulkan formats and supported device limits are replayed; extension
  formats, rejected modules, incompatible state and missing variants remain on
  the original on-demand path. The pipeline cache is limited to 512 recipes and
  2 MiB. The initial replay is capped at 128 recipe attempts and an 8-second
  soft budget checked between compilations (one driver call can exceed it).
  After device loss expensive pipeline warmup is skipped to favor recovery.
- Android shows actual module and pipeline recipe processing, not an invented
  global completion percentage. Empty caches learn as the game renders;
  no fake progress is displayed just to fill time.
- The module journal is limited to 32 MiB and 1024 entries; each journal's
  pending writer queue is limited to 4 MiB. Runtime writes are asynchronous.
  A full cache does not prevent gameplay.
- Module cache identity incorporates a CMake content fingerprint of the actual
  shader translator, SPIR-V builder and direct patch/compiler dependencies,
  plus the existing GPU/driver/pipeline-cache UUID path. Pipeline identity also
  includes the native backend and recipe format. An unrelated application
  update does not invalidate these caches. This change invalidates earlier
  app-build-keyed files one time. Reconfiguration tracks fingerprint inputs.
- Bad records, truncated writes and incompatible fingerprints are discarded.
  Failed warmup never inserts a failed pipeline into the regular draw cache.
  Rejected shader modules are translated on demand, as before.
- First conservative optimizer removes optional SPIR-V debug/source/line and
  no-op instructions, without relaxing float precision or changing resource
  interfaces. Driver rejection retries the original translation.

## Current boundaries

VSE learns from successful draws and supports translated native variants,
including existing Vesper Water native-material/vertex-wave, Reforged Shadows
and Phantom options. Independent generated post-processing and legacy
replacement shaders without durable variant keys still use the existing
path. This phase does not scan every installed game shader archive. Unknown
combinations continue through the existing async or synchronous compiler.
The pipeline replay cap deliberately protects mobile memory and startup time.

Next phases: archive discovery with accurate entry/variant metadata,
independently versioned patch registry, GPU-specific safe optimization passes
with measured output and performance, and smarter warmup prioritization and
eviction. Android display and actual Vulkan driver execution still require
device validation. Desktop shares the native module and pipeline journals;
its dedicated progress screen is not implemented.

Standalone verification: build tests/vesper_shader_tests.cpp with C++20,
-Isrc -pthread and pass a disposable journal path. Tests cover module reflection,
pipeline recipe round-trips, depth-only variants, state changes, invalid values,
truncation, incompatible fingerprints and journal recovery.

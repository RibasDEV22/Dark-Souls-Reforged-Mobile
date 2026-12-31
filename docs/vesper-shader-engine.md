# Vesper Shader Engine — startup verification (phase 3)

VSE is part of the shared Vulkan backend, with separate persistent journals for
translated shader modules, known source variants and normalized graphics pipeline
recipes, alongside the native Vulkan driver cache.

## Startup gate

Before the renderer reports Vulkan ready and emits the first frame:
1. Load and check existing module records against the compiler fingerprint and
   device identity. Restore compatible Vulkan shader modules.
2. Read the game-build-scoped source catalog and the bounded queue of shaders
   registered before the device is ready. Rebuild missing or invalidated known
   variants using their recorded translation options and current patch passes.
3. Replay compatible recorded graphics pipeline recipes using the real Vulkan
   compiler. All retained recipes are considered; there is no eight-second
   deadline. Keep at most 128 prewarmed live pipeline handles; additional
   successful compilations contribute to the native driver cache and release
   their temporary handles.
4. Flush queued module/source records and save the driver cache before completing
   startup. Android's overlay reports actual progress by phase.

This runs before the first rendered frame, not before the guest executable
starts. New shader combinations discovered later use normal runtime compilation
and are learned for subsequent launches. Device-loss recovery skips expensive
pipeline warmup. Invalid, unsupported or rejected variants use the existing
fallback rather than blocking launch forever.

## Persistence and safety

Modules: 32 MiB / 1024 records; source catalog: 32 MiB / 2048 records, maximum
256 KiB per shader; initial registration queue: 128 records / 8 MiB; pipelines:
2 MiB / 512 recipes. Each journal has a bounded asynchronous writer queue.
Source bytes are recorded locally on the user's device; no game shaders are
bundled. A full journal does not prevent rendering.

Source identity follows the installed game build. Source hashes and encoded
translation options are validated when reading. Compiler identity includes the
actual translator, SPIR-V builder and patch registry content fingerprint; GPU
and driver identity remain bound to the module and driver caches. Pipeline
recipes store exact shader keys and normalized vertex, topology, raster,
depth/stencil, blend, attachment and render-pass/dynamic state, never process
pointers or raw Vulkan handles. Incompatible or truncated records are discarded.
Previously app-keyed recipe journals may be invalidated once by this migration.

## Patch registry

Two initial conservative, independently named passes:
- Scalar 32-bit integer identities and constant folding (no floating-point
  reassociation or memory/control-flow changes; out-of-range shifts unchanged).
- Removal of optional SPIR-V debug/source/line metadata and no-ops.

If optimized translation fails or the Vulkan driver rejects the resulting
module, the backend retries the original translation. Existing material options
remain part of the precise shader-variant key, including the current Vesper
Water native-material/wave, Reforged Shadows and Phantom options.

## Boundaries

This is not an exhaustive offline archive scanner. On a fresh install, only
registered or otherwise observed variants can be prepared; future combinations
and independently generated post-processing shaders without durable variant
keys remain on the existing rendering path. ReShade-style post-processing
integration, GPU-specific optimization policies, archive discovery and desktop
progress UI are future work. No FPS or visual-equivalence measurements on a
physical Vulkan device have been made in this phase.

## Standalone checks

Build the CMake vesper_shader_tests target, or use:
```sh
c++ -std=c++20 -pthread -Isrc -Ithird_party/spirv \
  tests/vesper_shader_tests.cpp src/hle/nvn/shader/translator.cpp -o vse_test
./vse_test /tmp/vse-test-cache
```

Checks cover module, source and pipeline format round-trips, exact options,
corrupt records, journal flush/recovery, discovery boundaries, integer folding
and a synthetic fragment translation with and without patches.

# DSRM Enhanced Optimization Engine

## Purpose and scope

The Enhanced Optimization Engine (EOE) is the pre-launch coordinator for the
existing DSRM rendering, shader, cache, compatibility and performance systems.
It is not a replacement renderer and does not introduce a second shader
compiler, a second pipeline cache, or a second texture/geometry allocator.

The first implementation deliberately reuses the Vulkan backend and Vesper
shader infrastructure. It prepares work that the game has actually exposed
and that DSRM has persisted. It does not claim to statically discover every
shader hidden inside game archives.

## Verified repository architecture

- Android entry activity: `GameActivity`, a `NativeActivity`.
- Native Android entry: `src/platform/android/android_main.cpp`.
- Game load/entry seam: `StartGame()` calls `LoadGame()`, then
  `RunGame()`. The EOE preparation call is between those operations.
- Graphics front end: NVN command recording in `commands.cpp`; command lists
  are executed by the `Backend` interface.
- Android gameplay renderer: `RecoveringBackend` / `VulkanBackend`.
  The backend reports actual physical-device properties and Vulkan feature
  support. The recovery wrapper can replace a lost device.
- Shader input: guest NVN program registration supplies the original shader
  bytecode and translation options. The source catalogue learns those inputs
  at runtime.
- Shader compiler: the Maxwell/NVN translator emits SPIR-V. Vesper applies
  conservative, versioned transformations before creating Vulkan shader
  modules.
- Pipeline preparation: normalized recipes are restored and passed through the
  real Vulkan pipeline creation path. The driver pipeline cache is opaque
  driver-owned data, not a fabricated pipeline list.
- Build: C++20, Android NDK/CMake, ARM64 runtime. Host-only tests are available
  through CMake/CTest.

The Android manifest advertises GLES 3.2 as a platform requirement, but the
current gameplay backend selected by `CreatePlatformBackend()` is Vulkan.
The repository search found no GLES gameplay backend or `glCompileShader` /
`glCreateProgram` implementation. OpenGL ES preparation is therefore marked
unsupported by this implementation; the engine does not report GLES shaders
or pipelines as prepared.

## Launch sequence

The Android worker now runs:

1. `LoadGame(run_cfg)` loads the actual target image and establishes its build
   identity.
2. `PrepareBackendForGameLaunch()` asks the active backend to prepare.
3. `VulkanBackend::PrepareForLaunch()` initializes the Vulkan device and
   capability profile on the existing background startup worker.
4. Existing Vulkan initialization validates/loads the native pipeline cache,
   then invokes the Vesper startup path.
5. Vesper restores eligible cached SPIR-V modules, repairs previously observed
   shader variants, and recreates known pipelines through actual Vulkan
   compilation.
6. Cache writes are flushed where possible.
7. The startup worker calls `RunGame()` and enters guest code.

A failed or unavailable preparation result is logged and does not become a
new launcher gate. The game still follows its normal runtime path. Required
shaders/pipelines can still compile on demand.

The pre-launch call initializes the real backend earlier than before. This
moves the renderer's normal device/resource initialization into the loading
stage; it does not allocate a second renderer or duplicate the persistent
caches.

## Module responsibilities

### Enhanced Analysis Engine

Implemented in `src/hle/nvn/enhanced_optimization/engine.h`.

The profile records the selected physical GPU and its vendor/device/driver/API
versions, Vulkan pipeline-cache UUID, active custom-driver status, supported
compression/rendering/timing features, target/display rates, selected runtime
feature flags, memory ceiling and thermal cap. Vendor families such as
Adreno, Mali, Xclipse and PowerVR are descriptive labels. Feature flags are
the compatibility gates; vendor names alone never authorize an optimization.

The game build ID is recorded alongside the device profile. The profile is
available to the launcher summary and is refreshed when a Vulkan renderer is
recreated.

### Enhanced Shader Precompiler

The EOE coordinates Vesper rather than duplicating it:

- Vesper restores previously validated SPIR-V modules from its compiler-ID
  scoped journal.
- The source catalogue is keyed to the actual game build and variant signature.
  It stores shader inputs observed through the NVN program registration path.
- A later launch can translate/revalidate those stored inputs and create
  Vulkan shader modules before guest entry.
- The Vulkan driver must accept a shader module. A rejection does not poison
  the ordinary demand-driven path.
- Variants never seen by DSRM remain unknown until gameplay exposes them. On a
  cold installation, the engine may have no saved variant sources to compile.
- There is no arbitrary ROMFS/archive scan and no assumption that a shader
  source file exists in the repository.

SPIR-V translation is the supported precompiler path. No GLES source compiler
or GLES runtime is currently integrated.

### Enhanced Pipeline Cache

Two existing cache layers are intentionally retained:

1. **Vulkan driver cache:** DSRM validates the Vulkan cache header against
   vendor ID, device ID and pipeline-cache UUID before passing opaque data to
   the driver. It writes through the existing temporary-file/replace path.
2. **Vesper recipe journal:** recipes contain normalized pipeline inputs, not
   live Vulkan handles. Each known recipe is decoded, checked against current
   shader/layout dependencies and rebuilt using the real pipeline builder.
   The startup limit is the existing retained-pipeline limit; remaining
   recipes stay on disk and may be built on demand.

Compiler and backend inputs are included in the `DSR_VSE_SHADER_ID` and
`DSR_VSE_PIPELINE_ID` fingerprints. Cache corruption, mismatched driver
identity, shader compiler changes and recipe schema changes retain their
existing validation/invalidation paths.

### Enhanced Efficiency Patch Engine

Implemented in `src/hle/nvn/enhanced_optimization/patch_engine.h` and
connected to Vesper's `patch_registry.h`.

The registry requires a unique ID, category, version, API/stage compatibility,
rollback support and a compile-time metadata integrity value. The shader
compiler fingerprint additionally covers the patch implementation inputs.

Currently registered patches:

| ID | Category | Actual operation | Fallback |
|---|---|---|---|
| `shader.integer-fold-32` | Rendering | Existing conservative integer-fold translation pass | Original translator |
| `shader.strip-debug-metadata` | Rendering | Removes optional SPIR-V debug/source metadata | Original module is retained if translation or driver validation fails |

Configuration, resource and native-code categories are defined but have no
active patch descriptors yet. This is intentional: there are no blind
executable-instruction patches. Any future native patch requires source-level
analysis, exact target-build compatibility and an explicit integrity/rollback
path before registration.

The engine counts applied, skipped and rolled-back patch events during the
preparation window. Those are event counts, not a claim that every unique
shader received every patch.

### Enhanced Memory Optimizer

The EOE deliberately reuses existing memory owners:

- Geometry Manager segmented storage and prehash quotas.
- Texture RAM cache/LRU and disk cache.
- Existing BC-to-ETC2/ASTC conversion and bounded background queue.
- Existing memory ceiling, thermal pressure and Android performance hints.
- EPE admission limits and the Enhanced GPU Scheduler queue governor.

The EOE does not introduce a second texture cache, force a global cache purge,
or move live GPU resources across device lifetimes.

### Enhanced GPU Optimizer

The Vulkan device profile records actual feature support for BC, ETC2, ASTC,
anisotropy, geometry shaders, dynamic rendering, memory-budget queries,
display timing and fragment shading rate. Existing backend branches remain
responsible for applying supported features. An unsupported extension is not
enabled by the EOE.

Adreno, Mali, Xclipse and PowerVR family classification is informational.
Capabilities and existing backend checks determine whether a path can run.
There is no separate vendor-name-only patch path.

### Enhanced Compatibility Engine

- A cache is accepted only after its identity/format validation.
- Shader-module and pipeline creation failures are counted and logged.
- A driver rejection of transformed SPIR-V retries the original translator
  output where possible.
- Pre-launch preparation failure does not block guest entry.
- User cancellation is checked between cache entries, variants and pipeline
  recipes. An in-progress Vulkan driver call is allowed to finish; it is never
  interrupted unsafely.
- Critical EPE thermal/memory pressure skips optional shader/variant/pipeline
  preparation. Device initialization still occurs because the gameplay
  renderer requires it; demand-driven compilation remains available.

## Launcher UI and truthful progress

`EnhancedOptimizationOverlay` is driven by the native packed progress value.
The displayed stages map to the actual Vesper operations:

| Stage | Native operation |
|---|---|
| Analysis | Vulkan device/cache identity and runtime profile |
| Shader modules | Successful cached `vkCreateShaderModule` restores |
| Variants | Previously observed sources revalidated/retranslated |
| Pipelines | Actual recipe processing and Vulkan pipeline creation |
| Finalize | Journal flush and native pipeline-cache write |

The summary is populated from native counters: GPU/API/driver, cache state,
module and variant counts, pipeline counts, patch events, target/display
rates, memory ceiling, thermal cap and EPE tier. A stage with no known work is
not assigned an invented percentage. The “skip optional preparation” control
requests cancellation between tasks, not inside Vulkan compilation.

## Known limitations and next gates

- The first-ever launch may have no saved shader sources or pipeline recipes.
  Gameplay learns those exact variants; subsequent launches can prepare them
  earlier.
- GLES gameplay rendering and GLES shader precompilation are not implemented.
- Configuration/resource/native-code patch categories currently have no
  active descriptors.
- Game archives are not scanned or modified; original assets remain untouched.
- The full Android APK has not yet been validated for this implementation.
  Host regression tests are registered in CMake but still need to be executed.
- No FPS or stutter improvement is claimed until matched-scene device captures
  compare cold/warm startup, render-thread time, p95/p99 frame time, shader
  misses, pipeline misses, memory use and thermals across Adreno, Mali and
  Xclipse devices.

## Validation commands

From a host build directory:

```sh
cmake -S . -B build
cmake --build build --target enhanced_optimization_engine_tests vesper_shader_tests
ctest --test-dir build --output-on-failure -R 'enhanced_optimization_engine_tests|vesper_shader_tests'
```

The Android validation must additionally compile the ARM64 Release APK and
test first launch, warm launch, cancellation, cache corruption, driver change,
critical memory/thermal pressure and fallback to demand-driven compilation on
real devices.

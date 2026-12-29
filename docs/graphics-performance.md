# Graphics, reconstruction and performance

This guide describes the public-facing rendering architecture of Reforged Mobile. Development features are not necessarily included in the latest downloadable release. Experimental features may be disabled, incomplete or incompatible with particular drivers.

## Performance-first rendering: how Reforged differs from dsr-native

Reforged Mobile builds on kvse's dsr-native foundation. It is not simply a high-end graphics preset or an additional layer of filters. Its rendering direction includes replacing selected original effects with Android-oriented implementations, retaining compatible original paths where needed, and making quality independently configurable. A replacement can be more efficient than the original effect at comparable quality; an additional effect can increase cost. Neither outcome should be assumed without measurement.

Mid-range devices are part of the intended audience alongside flagship hardware. Adreno, Mali and Xclipse have different driver behavior, memory bandwidth and shader execution characteristics. Native Android-oriented design is an optimization opportunity, not proof of universal speed gains. A Snapdragon 8-class device is not a universal requirement established by this project.

| Area | Reforged approach | Development status |
| --- | --- | --- |
| Enhanced Post-Processing | Independent configurable effects replacing selected original effects | Implemented; ongoing refinement |
| Integrated ReShade-style suite | Mobile-aware effect composition and presets | In development; not desktop ReShade |
| Vesper Water | Independent scalable water shading | In development |
| Enhanced Lighting | Proposed independent lighting improvements | Proposal |
| Enhanced Frame Generation | Intermediate frame presentation | Partially implemented |
| Advanced upscaling / ESR | Image reconstruction beyond basic scaling | Partially implemented / experimental |

These statuses describe development, not guaranteed availability in a downloadable release.

## Why mobile-oriented effects matter

Mobile GPUs operate within sustained power, bandwidth and thermal budgets. Full-screen effects can be limited by texture reads, render-target writes and intermediate allocations rather than arithmetic alone. The design priorities are to avoid unnecessary passes, choose appropriate precision, reuse compatible resources, and scale expensive effects independently. These are engineering objectives, not a claim that every optimization is already deployed.

Enhanced Post-Processing should be evaluated effect by effect. Ambient occlusion can emphasize contact shading without changing the underlying geometry; bloom and grading affect presentation rather than scene complexity. Depth of field and motion blur should remain independently adjustable. Replacing an original pass is different from stacking another pass on top of it. The desired outcome is better quality at a comparable cost, or comparable quality at a lower cost, where measurements support it.

Vesper Water follows the same principle: scalable reflection and surface shading budgets rather than a mandatory maximum-quality effect. Its development presets allow different trade-offs; material compatibility and fallback behavior remain important.

Enhanced Lighting is a proposed direction, not a completed replacement of the original lighting system. Its feasibility and cost must be evaluated separately from existing post-processing and shadow controls.

## Comparing performance fairly

There is no universal winner between dsr-native and Reforged Mobile established by the documentation alone. Compare equivalent game versions, devices, drivers, scenes, internal and output resolutions, frame caps and visual settings. Record the build identifiers, enabled effects, warmup period and sustained test duration. Report real rendered FPS separately from generated presentation FPS, frame-time percentiles, visible artifacts and thermal behavior. A maximum-quality preset should not be compared with a low-quality baseline as though the visual workloads were identical.

Community benchmark submissions should include device model, GPU, driver, build, scene, settings and measurement method. Results should remain device-specific until independently reproduced. No controlled comparative benchmark is supplied in this guide.

## Rendering pipeline

Reforged extends the native ARM64 compatibility runtime with Vulkan rendering controls. Internal rendering resolution, output resolution and display refresh rate are separate concepts. Lowering internal resolution reduces the number of pixels shaded; reconstruction then attempts to recover a clean output image. Output resolution determines the final image size, while refresh rate determines how often the display can present it.

A useful conceptual pipeline is scene rendering, depth-aware effects, image reconstruction, final presentation and interface composition. Actual ordering varies by effect and build; interface elements should remain sharp and should not accidentally receive gameplay blur.

### Understanding the performance budget

At 30 real FPS, each frame has approximately 33.3 ms; at 60 FPS, 16.7 ms. These are mathematical frame budgets, not measured Reforged results. CPU submission, GPU execution and presentation can overlap, so their timings should not simply be added. A lower average GPU time does not necessarily improve FPS when the CPU or frame limiter is the bottleneck.

| Control | What it changes | Important distinction |
| --- | --- | --- |
| Internal render scale | Game scene buffer dimensions | Usually requires resource reinitialization |
| Output scale | Presentation image dimensions | Can adapt without resizing the game scene |
| Shading rate | Shading frequency for eligible draws | Requires compatible Vulkan hardware |
| Frame cap | Target real-frame cadence | Does not increase rendering throughput |
| Frame generation | Additional presentation images | Does not increase simulation frequency |

## Upscaling and anti-aliasing

FXAA reduces visible edge aliasing with a relatively inexpensive image-space filter. FSR 1 provides spatial reconstruction from a lower-resolution frame; RCAS sharpening can restore perceived detail but excessive sharpening exaggerates noise and halos. Neither technique creates genuine additional geometry detail.

ESR's current spatial path is an experimental, opt-in Reforged reconstruction pass with Low, Medium, High and Ultra quality levels. It combines edge-aware spatial filtering, diagonal-edge treatment, bounded detail reconstruction and optional verified-depth separation on higher profiles. Quality, precision, edge coverage and sharpness are independently configurable in development builds. The spatial quality default is Off, and the verified native integration targets the Switch 1.0.0 final tone-map / pre-HUD boundary. It uses the existing internal render-scale source and does not resize the game's render targets during gameplay. If ESR resources, shaders or command recording are unavailable, the existing presentation path remains the fallback.

Temporal accumulation is a separate research path. Its source capture and temporal strength are off by default and are not a production-ready temporal upscaler. It requires compatible real-frame history and depth data; native game jitter and authoritative per-object motion vectors are not claimed. Camera cuts, disocclusion, transparency, rapidly moving objects and missing depth can make history unreliable. Treat temporal reconstruction as experimental, not as a capability implied by spatial ESR.

### ESR mobile optimization

The experimental reconstruction path includes precision selection, quality specialization and adaptive quality management. Reduced precision is a driver-dependent optimization, not a guarantee of hardware FP16 execution. High precision remains important for coordinates and depth calculations. The adaptive mode uses available GPU timing to adjust reconstruction quality within a selected ceiling; it does not dynamically resize the game's internal scene buffers. Compatible fallback paths preserve rendering when an optimized variant cannot be used.

## Enhanced Frame Generation (EFG)

EFG is a partially implemented, experimental presentation technology intended to estimate intermediate images between real rendered frames. A 30 FPS baseline can theoretically produce a 60 FPS presentation cadence, but the simulation and input sampling do not become 60 FPS simply because extra images are displayed.

Development has addressed final-color capture, FIFO presentation phases, recovery, asynchronous GPU profiling, adaptive budgets and mobile shader efficiency. The goal is smooth delivery rather than merely increasing an FPS counter. Generated frames can contain artifacts around moving characters, particles, occlusion boundaries and interface elements. Additional GPU work and latency may outweigh benefits on slower devices.

The experimental architecture separates real-frame capture, motion estimation, intermediate-image synthesis and presentation scheduling. Hybrid optical flow estimates image-space movement from consecutive frames. Confidence and quality checks are important when movement cannot be reliably inferred. Resource pressure, invalid history and failed preparation must favor real-frame presentation rather than forcing synthetic output. These are implemented development components and safeguards, not proof of production-ready interpolation.

Use a stable baseline before enabling EFG. Compare frame pacing, responsiveness and heat, not just displayed FPS. Frame duplication is not equivalent to interpolation. Public availability and quality remain build-dependent.

## Reforged post-processing and future ReShade-style suite

Existing enhanced effects include bloom, ambient occlusion, depth of field, color grading, vignette and subtle camera motion blur. Bloom spreads bright highlights; ambient occlusion emphasizes contact shading; depth of field changes perceived focus; grading adjusts color and contrast. These are separate effects with different costs.

The planned integrated ReShade-style suite aims to unify these controls into a modular, mobile-aware visual pipeline. This is a roadmap, not a claim that desktop ReShade is bundled or that its add-ons are compatible. Proposed priorities include configurable effect ordering, independent quality controls, reusable presets, predictable color handling and adaptive performance budgets. Applying ambient occlusion before optical blur is a design goal where appropriate. Interface and title screens must remain protected from unintended full-screen blur.

### Effect-specific optimization

Development includes low-resolution bloom extraction and blur, reusable intermediate buffers and pre-interface composition. Enhanced depth effects use depth-aware reconstruction where compatible; their ambient occlusion and focus approximations are not necessarily equivalent to the original game's algorithms. Independent effect controls allow comparisons without disabling unrelated native effects. Optional adaptive brightness is an experimental display-space adjustment, not a replacement for native HDR exposure.

## Enhanced depth effects: AO and DOF

Reforged implements its own mobile-oriented depth-aware effects, not merely stronger settings for the original shaders. The verified native integration targets Switch 1.0.0. It observes compatible world depth and original regional effect controls, preparing replacements before selectively bypassing original AO and DOF. Essential original tone mapping is retained. Unsupported or invalid inputs use compatible fallback behavior; transitions may still briefly lose an effect.

### Enhanced Ambient Occlusion (AO)

The custom contact-shading approximation uses depth-relative curvature and perspective-scaled sampling to emphasize nearby surface contacts while reducing false dark outlines. Depth-aware reconstruction softens contacts and rejects samples across discontinuities. Regional native enable state and captured AO parameters inform the effect on supported builds. User intensity is adjustable from 0 to 200 percent. This is a screen-space approximation, not ray tracing or a claim of full GTAO equivalence.

### Enhanced Depth of Field (DOF)

The custom optical filter uses signed near/far circle-of-confusion estimates, native focal parameters when verified, and adjustable focus presets. A weighted disk filter adapts its sample budget to blur strength. Direction-aware depth rejection protects foreground/background boundaries and sky silhouettes. Supplemental near-surface and background tuning adapts the original effect to Reforged's visual direction without changing camera gameplay.

### Shared mobile pipeline

AO and DOF share reduced-resolution preparation and depth-aware full-resolution composition, avoiding independent full-resolution pipelines for every effect. AO-only preparation can avoid scene-color reads. Both effects operate before HUD composition on compatible frames. The implementation is not identical to the original pre-transparency AO pipeline. Visual quality and net GPU savings require device measurements.

## Enhanced Occlusion Culling

Unlike ambient occlusion, which changes shading, occlusion culling attempts to avoid rendering geometry that is hidden. Reforged's temporal implementation uses recent GPU visibility-query evidence for eligible opaque draws. Missing, stale or inconclusive evidence preserves normal rendering. Sensitive depth-producing, transparent, water and other unsupported draws are excluded.

Off, Adaptive and Performance modes balance query and CPU bookkeeping costs. Work is bounded per frame, and the system can suspend itself when culling yields too little benefit. No additional blocking query waits are intended. Recent visibility is not proof of current visibility: moving occluders and camera transitions can produce brief disocclusion artifacts. The current system is not hierarchical-Z or BVH culling. It is incompatible with the skip-prepass path; compare identical scenes with culling off and on before drawing performance conclusions.

## Enhanced Anti-Aliasing — nine quality configurations

| Method | Low | Medium | High |
| --- | --- | --- | --- |
| FXAA / Edge Search | Lower-cost edge filtering | Balanced edge filtering | Higher-quality edge search |
| Directional AA | Basic directional filtering | Balanced directional filtering | Higher-quality directional filtering |
| Hybrid AA | Lower-cost combined filtering | Balanced combined filtering | Higher-quality combined filtering |

FXAA / Edge Search extends the inherited image-space edge filtering approach. Directional AA uses edge orientation to guide spatial smoothing. Hybrid AA combines spatial filtering strategies. Each family offers three quality settings, with Off as a separate option. Higher quality is intended to trade additional filtering work for improved edge treatment, not guarantee a better result in every scene.

These filters operate on current-frame imagery, not multisampled geometry or temporal history. They can reduce visible stair-stepping but cannot recover all subpixel detail or eliminate temporal shimmer. Fine foliage, thin geometry and moving edges remain useful comparison cases.

ESR separately includes experimental diagonal edge coverage and reconstruction controls; this is not a fourth standalone AA family. FSR 1 and RCAS are reconstruction and sharpening technologies, not additional standalone AA methods.



Reforged extends the inherited FXAA path with directional and hybrid spatial filters, each with multiple quality levels. Compatible composition can combine AA and depth effects without a dedicated AA intermediate. These are spatial methods, not TAA, MSAA or SMAA. Existing FXAA remains a compatibility fallback.

## Vesper Water

Vesper Water is an independent enhanced water shading system adapted from Lite Core technology. Its goal is to improve surface appearance while preserving the environmental character of the original game. Configurable waves, reflections, tint and opacity can improve visual depth without imposing one identical appearance on every area.

Recent development includes adaptive scene response, verified material compatibility, environmental sampling, cache refinement and resilient fallback. The independent surface shader remains the primary enhancement; original environmental parameters can inform its appearance without replacing the enhancement itself. Low through Ultra presets provide different quality and cost trade-offs. Unsupported materials should retain a compatible original rendering path.

Water is especially sensitive to transparency, reflection availability and scene-specific lighting. A visible option does not prove that every water surface is enhanced.

## Vesper Shader Engine

The shader engine is designed to reduce runtime compilation interruptions by preparing known compatible shaders and pipelines before gameplay. Development includes startup progress, pipeline warmup, compatible cache reuse and verification or repair of known shaders before the first frame.

A shader cache is not a universal precompiled library: GPU architecture, driver versions, rendering settings and game content affect compatibility. Previously unseen variants may still require compilation during gameplay. The goal is to minimize avoidable stutter, not guarantee that all possible shaders are compiled or optimized in advance. Future work may extend safe optimization and integration with the visual effects suite.

## Vulkan and CPU optimization

Development has targeted shared pipeline caches, framebuffer reuse, redundant binding reduction, submission waits, occlusion query management, texture decoding, texture worker scheduling and memory cache efficiency. These changes aim to reduce CPU overhead, GPU stalls and allocation pressure while preserving correct rendering.

Adaptive output can reduce presentation cost during sustained GPU pressure and restore quality when headroom returns. Compatible hardware may use reduced shading rates for eligible geometry while protecting transparent surfaces, UI and sensitive passes. Frame caps, presentation modes and thermal-aware settings help stabilize delivery. No optimization guarantees identical gains on every device.

### Adaptive output and thermal management

Adaptive output can reduce presentation resolution and bypass selected presentation filters during sustained GPU pressure, then restore quality after a longer period of headroom. It does not resize internal game buffers during play. Compatible hardware shading-rate support can reduce shading frequency for opaque world geometry while excluding HUD, transparent, alpha-tested and depth-only draws.

Optional thermal control responds to Android thermal status by limiting the real-frame cap, bounded by the user's selected cap. Supported Android versions may additionally expose thermal forecasting. Refresh-grid pacing is used only at compatible display/FPS ratios; ordinary deadline pacing remains available. Low-latency presentation requests a smaller swapchain where supported.

### Live versus restart-required settings

Supported presentation and post-processing settings can be applied at frame boundaries. Changes to internal resolution, shadow-map resources, GPU drivers and initialization-only memory policies can require restarting. First use of a new shader variant can still cause compilation work. A live setting is not evidence that every game version or driver supports its underlying feature.

## Drivers, presets and diagnostics

Custom GPU drivers are device-dependent. A driver intended for one GPU family is not automatically compatible with another. Start with a known working driver and conservative preset. Graphics presets and optimization packages can simplify repeatable configuration; inspect imported settings and use trusted sources.

Measure real frame times, 1% lows, CPU/GPU timings where available, memory and temperature. Compare the same scene under similar conditions. Change one option at a time, and reduce demanding effects if sustained performance deteriorates.

## Status and roadmap

- Existing foundation: Vulkan settings, scaling, configurable post-processing, performance diagnostics and driver controls.
- Development and experimental: ESR, EFG, adaptive Vesper Water and shader-engine startup preparation.
- In development: integrated ReShade-style suite, Vesper Water and broader shader preparation.
- Partially implemented: enhanced frame generation and advanced upscaling / ESR.
- Proposed direction: enhanced lighting, improved temporal stability and more adaptive quality management.

Exact availability depends on the installed build. No universal FPS, image-quality or compatibility guarantee is made.

[Return to documentation index](../README.md)

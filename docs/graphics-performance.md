# Graphics, reconstruction and performance

This guide describes the public-facing rendering architecture of Reforged Mobile. Development features are not necessarily included in the latest downloadable release. Experimental features may be disabled, incomplete or incompatible with particular drivers.

## Rendering pipeline

Reforged extends the native ARM64 compatibility runtime with Vulkan rendering controls. Internal rendering resolution, output resolution and display refresh rate are separate concepts. Lowering internal resolution reduces the number of pixels shaded; reconstruction then attempts to recover a clean output image. Output resolution determines the final image size, while refresh rate determines how often the display can present it.

A useful conceptual pipeline is scene rendering, depth-aware effects, image reconstruction, final presentation and interface composition. Actual ordering varies by effect and build; interface elements should remain sharp and should not accidentally receive gameplay blur.

## Upscaling and anti-aliasing

FXAA reduces visible edge aliasing with a relatively inexpensive image-space filter. FSR 1 provides spatial reconstruction from a lower-resolution frame; RCAS sharpening can restore perceived detail but excessive sharpening exaggerates noise and halos. Neither technique creates genuine additional geometry detail.

ESR is an experimental Reforged reconstruction system. Its development includes source-grid reconstruction, diagonal edge handling, geometry-guided spatial filtering, precision variants and mobile quality budgets. Optional temporal processing attempts to reuse compatible history to improve stability. Depth validation, reactive rejection and optical consistency checks help prevent invalid history from contaminating the current image. Memory recovery and fallback paths are important on mobile GPUs.

Spatial reconstruction does not require previous frames; temporal reconstruction does. Camera cuts, rapidly moving objects, transparency and missing depth information can reduce temporal reliability. ESR should fall back to a suitable spatial path when temporal inputs are unavailable. Earlier temporal smoothing experiments were removed; their presence in historical development does not imply current support.

## Enhanced Frame Generation (EFG)

EFG is an experimental presentation technology intended to estimate intermediate images between real rendered frames. A 30 FPS baseline can theoretically produce a 60 FPS presentation cadence, but the simulation and input sampling do not become 60 FPS simply because extra images are displayed.

Development has addressed final-color capture, FIFO presentation phases, recovery, asynchronous GPU profiling, adaptive budgets and mobile shader efficiency. The goal is smooth delivery rather than merely increasing an FPS counter. Generated frames can contain artifacts around moving characters, particles, occlusion boundaries and interface elements. Additional GPU work and latency may outweigh benefits on slower devices.

Use a stable baseline before enabling EFG. Compare frame pacing, responsiveness and heat, not just displayed FPS. Frame duplication is not equivalent to interpolation. Public availability and quality remain build-dependent.

## Reforged post-processing and future ReShade-style suite

Existing enhanced effects include bloom, ambient occlusion, depth of field, color grading, vignette and subtle camera motion blur. Bloom spreads bright highlights; ambient occlusion emphasizes contact shading; depth of field changes perceived focus; grading adjusts color and contrast. These are separate effects with different costs.

The planned integrated ReShade-style suite aims to unify these controls into a modular, mobile-aware visual pipeline. This is a roadmap, not a claim that desktop ReShade is bundled or that its add-ons are compatible. Proposed priorities include configurable effect ordering, independent quality controls, reusable presets, predictable color handling and adaptive performance budgets. Applying ambient occlusion before optical blur is a design goal where appropriate. Interface and title screens must remain protected from unintended full-screen blur.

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

## Drivers, presets and diagnostics

Custom GPU drivers are device-dependent. A driver intended for one GPU family is not automatically compatible with another. Start with a known working driver and conservative preset. Graphics presets and optimization packages can simplify repeatable configuration; inspect imported settings and use trusted sources.

Measure real frame times, 1% lows, CPU/GPU timings where available, memory and temperature. Compare the same scene under similar conditions. Change one option at a time, and reduce demanding effects if sustained performance deteriorates.

## Status and roadmap

- Existing foundation: Vulkan settings, scaling, configurable post-processing, performance diagnostics and driver controls.
- Development and experimental: ESR, EFG, adaptive Vesper Water and shader-engine startup preparation.
- Planned direction: unified ReShade-style suite, broader shader preparation, improved temporal stability and more adaptive quality management.

Exact availability depends on the installed build. No universal FPS, image-quality or compatibility guarantee is made.

[Return to documentation index](../README.md)

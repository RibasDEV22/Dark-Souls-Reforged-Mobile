# Enhanced depth effects: AO and DOF

Reforged implements its own mobile-oriented depth-aware effects, not merely stronger settings for the original shaders. The verified native integration targets Switch 1.0.0. It observes compatible world depth and original regional effect controls, preparing replacements before selectively bypassing original AO and DOF. Essential original tone mapping is retained. Unsupported or invalid inputs use compatible fallback behavior; transitions may still briefly lose an effect.

### Enhanced Ambient Occlusion (AO)

The custom contact-shading approximation uses depth-relative curvature and perspective-scaled sampling to emphasize nearby surface contacts while reducing false dark outlines. Depth-aware reconstruction softens contacts and rejects samples across discontinuities. Regional native enable state and captured AO parameters inform the effect on supported builds. User intensity is adjustable from 0 to 200 percent. This is a screen-space approximation, not ray tracing or a claim of full GTAO equivalence.

### Enhanced Depth of Field (DOF)

The custom optical filter uses signed near/far circle-of-confusion estimates, native focal parameters when verified, and adjustable focus presets. A weighted disk filter adapts its sample budget to blur strength. Direction-aware depth rejection protects foreground/background boundaries and sky silhouettes. Supplemental near-surface and background tuning adapts the original effect to Reforged's visual direction without changing camera gameplay.

### Background focus correction

The fixed background focus plane uses a reciprocal-depth threshold of `0.035`, moving the far-background defocus boundary farther behind the playable near/mid scene while preserving the existing foreground response and blur sampling budget. This is a code-level tuning change; its visual result still requires an Android build and in-game validation.

### Shared mobile pipeline

AO and DOF share reduced-resolution preparation and depth-aware full-resolution composition, avoiding independent full-resolution pipelines for every effect. AO-only preparation can avoid scene-color reads. Both effects operate before HUD composition on compatible frames. The implementation is not identical to the original pre-transparency AO pipeline. Visual quality and net GPU savings require device measurements.

---

This article documents the development architecture, not a guarantee of public release availability.

[Full source guide](../graphics-performance.md) · [Technology index](README.md)

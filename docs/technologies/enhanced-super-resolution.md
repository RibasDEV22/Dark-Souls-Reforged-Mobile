[Technology index](technology.html)

# Advanced Upscaling / ESR

FXAA reduces visible edge aliasing with a relatively inexpensive image-space filter. FSR 1 provides spatial reconstruction from a lower-resolution frame; RCAS sharpening can restore perceived detail but excessive sharpening exaggerates noise and halos. Neither technique creates genuine additional geometry detail.

ESR is a partially implemented, experimental Reforged reconstruction system. Its development includes source-grid reconstruction, diagonal edge handling, geometry-guided spatial filtering, precision variants and mobile quality budgets. Optional temporal processing attempts to reuse compatible history to improve stability. Depth validation, reactive rejection and optical consistency checks help prevent invalid history from contaminating the current image. Memory recovery and fallback paths are important on mobile GPUs.

Spatial reconstruction does not require previous frames; temporal reconstruction does. Camera cuts, rapidly moving objects, transparency and missing depth information can reduce temporal reliability. ESR should fall back to a suitable spatial path when temporal inputs are unavailable. Earlier temporal smoothing experiments were removed; their presence in historical development does not imply current support.

### ESR mobile optimization

The experimental reconstruction path includes precision selection, quality specialization and adaptive quality management. Reduced precision is a driver-dependent optimization, not a guarantee of hardware FP16 execution. High precision remains important for coordinates and depth calculations. The adaptive mode uses available GPU timing to adjust reconstruction quality within a selected ceiling; it does not dynamically resize the game's internal scene buffers. Compatible fallback paths preserve rendering when an optimized variant cannot be used.

[Full documentation](https://github.com/RibasDEV22/Dark-Souls-Reforged-Mobile/blob/main/docs/graphics-performance.md)

[Documentation index](README.md)

# Enhanced Super Resolution (ESR)

Enhanced Super Resolution is Reforged's experimental image-reconstruction path. It is separate from the existing FSR 1 option and is not a machine-learning upscaler.

## FSR 1 and ESR are different paths

**FSR 1** is the existing spatial upscaler. It reconstructs an output image from a lower-resolution rendered frame; optional RCAS sharpening can be adjusted separately.

**ESR** is a Reforged-developed spatial reconstruction pass. Its current implementation combines the scene image with edge-aware spatial filtering, diagonal-edge treatment, bounded detail reconstruction and optional depth-informed separation. The quality setting selects different sampling budgets. Its goal is to improve the presentation of a lower-resolution source without changing the game's own simulation or geometry.

## Spatial ESR implementation

The experimental spatial path includes:

- Four quality levels above Off, from Low through Ultra.
- Independent reconstruction sharpness and edge-coverage controls.
- Optional depth-informed surface separation on higher quality levels when verified depth is available.
- Precision selection (Auto, driver-relaxed or FP32).
- An adaptive quality ceiling that can respond to measured GPU cost when timing data is available.
- A safe fallback to the existing presentation path if ESR resources, shaders or command recording are unavailable.

The verified integration targets the final tone-map / pre-HUD presentation boundary of the Nintendo Switch 1.0.0 build. ESR does not dynamically resize the original game's internal render targets; the existing render-scale setting determines the source resolution. ESR controls are in the advanced developer Graphics panel in builds that include them, and the spatial quality default is Off.

## Temporal work is separate and experimental

The project also contains research for temporal accumulation using compatible real-frame history, optical-flow checks and depth validation. This is **not the same as the current spatial ESR path**. Temporal strength and source capture are off by default and remain experimental. There is no claim of native engine jitter, authoritative object-motion vectors or a production-ready temporal upscaler.

Temporal reconstruction can be unreliable around camera cuts, disocclusion, transparency, rapidly moving objects and missing depth. The system must reject uncertain history or use the spatial / existing fallback path instead.

## What ESR does not promise

ESR cannot recover detail that was never present in the source image, does not add geometry, and does not guarantee a sharper image or higher FPS on every device. Reduced precision is driver-dependent and does not prove that a GPU executes every operation as FP16. Additional reconstruction work can cost more than it saves when the device is CPU-bound, memory-constrained or already near its GPU budget.

Compare the same scene, game build, driver, render scale and presentation settings. Record image quality, real rendered FPS, frame time and thermal behavior separately.

## Related documentation

- [Graphics and performance](../graphics-performance.md)
- [Enhanced Frame Generation](enhanced-frame-generation.md)
- [Technology index](README.md)
- [Public release notes](https://github.com/RibasDEV22/Dark-Souls-Reforged-Mobile/releases)

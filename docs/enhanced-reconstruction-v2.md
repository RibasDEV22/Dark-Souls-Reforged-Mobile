# Enhanced reconstruction v2 — Hybrid AA, clarity and low render scale

## Hybrid anti-aliasing

Hybrid modes remain selected through the existing `fxaa` values 7–9 (Low, Medium, High). The edge-search offset and subpixel correction are now separate terms. Subpixel correction is gated by a validated edge endpoint and by agreement between local coverage and the selected edge contrast. The final filtered sample is blended with the original center pixel to preserve fine texture and reduce over-smoothing on short edges.

The filter remains spatial and pre-HUD. It does not claim temporal anti-aliasing, motion-vector reconstruction, or recovery of detail absent from the source image. Edge search and directional modes remain available as alternatives. ESR Spatial takes precedence only when it performs a real upscale. At equal source/output dimensions its spatial shader is an intentional no-op, so the runtime now leaves the frame to the regular Enhanced AA/RCAS path instead of consuming the frame with a no-op reconstruction. During a real ESR upscale, the selected FXAA-family mode (Edge, Directional or Hybrid) now runs after spatial reconstruction; ESR's own diagonal coverage is disabled for that frame to avoid stacking two AA filters. With FXAA Off, the dedicated ESR diagonal-coverage control remains active.

## Enhanced Clarity

The existing Enhanced Detail pass is now scale-aware. It uses the already available source/output texel ratio to apply a modest additional luminance-only sharpening correction when a low-resolution source is enlarged. The correction remains bounded by local contrast and a neighborhood envelope to limit halos and coloured ringing. The Low preset also uses the shared phase/depth/coverage guards, with a milder correction than Medium/High/Ultra.

No new render pass, descriptor, texture, history buffer, or push-constant field is introduced. The existing Enhanced Detail switch is labelled **Enhanced Clarity** in the settings UI. It is still an optional effect and can be disabled.

This is spatial sharpening, not super-resolution: it improves perceived edge definition but cannot recreate true texture or geometry detail that was never rendered.

## 25% internal render scale

Android and desktop settings now expose 25% as the minimum internal render scale. The game render dimensions remain aligned to eight pixels; 25% of 720 lines therefore resolves to 184 source lines after alignment. HUD and presentation behavior remain governed by the existing sharp-HUD and output paths.

The fixed guest half/quarter-size targets are retained. At 25%, some of those targets are larger than the active scene source; this is intentional and avoids resizing their verified guest allocation assumptions. The setting is startup-only and still requires a game restart.

## Validation status

Source-level changes are committed. Runtime image quality, GPU cost, and compatibility at 25% still require Android device validation across Xclipse, Adreno and Mali. No performance or visual-quality benchmark is claimed until measured. Test Hybrid 7/8/9 with Enhanced Clarity on/off, ESR off/on, FSR off/on, HUD and UI scenes, plus the 25/50/75/100% scale options.

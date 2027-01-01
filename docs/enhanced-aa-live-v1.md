# Enhanced anti-aliasing — adaptive resolution policy

- Values 0–9 remain compatible: Off; FXAA (1–3); Directional (4–6); Hybrid (7–9). Value 10 selects Adaptive and is the default for new configurations.
- Adaptive mode reads the actual Vulkan source image and destination image extents at the final composite. It does not infer resolution from the display size, render-scale slider, or HUD dimensions.
- Near-native output uses FXAA quality; moderate enlargement selects a directional or hybrid tier; strong enlargement or a small source image selects a higher hybrid tier. Mali, Xclipse and Performance mode use one lower tier to bound cost. Explicit modes are never changed.
- AA is fused into the Enhanced composite before the HUD. ESR Spatial uses the same resolved AA mode after reconstruction, avoiding duplicate spatial filters. If the fused path cannot be recorded, the compatibility FXAA pass is attempted.
- Adaptive output no longer suppresses the enlarged/composite path when legacy AA is the only requested effect.
- Enhanced Temporal AA remains a separate, experimental temporal-accumulation stage. It requires ESR Spatial Medium+, a real upscale, verified depth and the verified pre-HUD game path. It is not full jittered TAA: native projection jitter and native object motion vectors are not yet available.
- Validation includes policy tests for native, moderate and strong upscales and reduced-power tiers. Runtime image quality, GPU cost and device coverage still require Android validation on Adreno, Mali and Xclipse hardware.

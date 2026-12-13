# Enhanced AA and live graphics
- Existing fxaa values 0/1/2 stay valid: off, FXAA low/medium. 3 high; 4–6 directional; 7–9 hybrid. Each method has 3 quality levels. Spatial only, not TAA/MSAA/SMAA; no motion history.
- Fused composition also handles AA-only and AA plus depth effects with no separate AA target unless FSR/RCAS/legacy color requires a tail. Old FXAA modules remain compatibility fallback; HUD alpha unchanged.
- AO intensity 0–200%, default 100; native zone settings still gate AO, zero means no Enhanced occlusion, cap darkness for readability. 19 words/76 bytes within existing 80-byte push range.
- AO intensity, all Enhanced optical switches and skip_hidden queue at render frame boundary; mode changes invalidate culling evidence in OccFrameEnd. Resource/guest settings (true resolution, shadow-map allocation, compression, driver) still require restart.
- Device/CI validation outstanding: compare native and odd resolutions, near walls, foliage, repeated toggles, AA with FSR, HUD clarity and GPU time.

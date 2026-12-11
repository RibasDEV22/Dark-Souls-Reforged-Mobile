# Enhanced Phantom V1 (Switch 1.0.0)
Static evidence: FUN_71006e531c registers Ghost_Tod / Ghost_ParamTod 0x52,
Phn_ColDif variants 0x122..0x131, Phn_FaceEye 0xa82. FUN_7100654544
registers persistent Ghost sets 0x52 and 0x53. These IDs are not shader hashes.
Native registry resolves primary/alternate stages per persistent pass, excludes
generic angular-alpha and neighboring character candidates, and only applies to
indexed, depth-tested, blended single-color draws with exact registered pair.
V1 changes the fragment RGB epilogue (preserves native animated edges, alpha,
discard, texture and vertex ABI). It supplies higher brightness to the existing
Bloom, without real lighting or modifying saves. Floating point scene targets
retain HDR values; normalized targets receive hue-preserving bounded brightness.
Unknown pair, failed module or failed pipeline uses native. No live capture or
hardware validation yet. Dedicated emission buffer, independent Fresnel and
procedural particles/distortion need actual material-varying and blend evidence.
Developer runtime uses frame-owned position/HP/map and exact registered actor
identity; palette tests are visual-only on owned offline bot, with normal combat
except the existing red invader mode. Palette names 16/20 are hypotheses; raw
palette selector allows validating native color mapping without changing saves.
Test normal/white/red/gold/blue, multiple gear types, camera distance, maps,
Bloom on/off, body and face, no residual local effect, and repeat spawn/remove.
Check PlayerMimic log and Enhanced Phantom selected VS/FS; render profiler
enhanced_phantom=1 means selected variant, not proof of visible pixels.

## Enhanced Phantom V2
Graphics > Enhanced Phantom: enhanced_phantom_quality 0 original, 1 low (pale-red emission), 2 medium (procedural grain, default), 3 high (crossing wisps), 4 ultra (fine filaments). No new texture, descriptor, pass or draw; original alpha, discard, animation, depth and blending remain. Red dominance plus a green ratio gate isolates red fragments inside the verified shared ghost material, not actor identity. Neutral cores remain native; red accents on other ghosts might also be enhanced. Screen-space patterns can move relative to the model when the camera moves. HDR ceilings 2.1/2.65/3.15/3.5; normalized targets 0.99. Bloom depends on scene format and postprocessing. Cache key includes quality and version; native fallback remains. Persisted, live, and import/export settings. No save or gameplay change. Device and GPU validation pending.

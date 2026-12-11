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

## V2 follow-up: render selection
The previous candidate selection rejected already-enhanced shadow receivers, required indexed/blended/depth-tested draws with exactly one bound attachment, and required RGBA rather than RGB output. These restrictions are independent of actual ghost material identity. Compose the phantom variant with the selected shadow options, admit only exact registered pairs on scene-size or matching-depth color targets with actual single RGB output, preserve attachment/alpha/blend/depth state, support RGB or RGBA exits, and retain generic negative controls. Registry scan is now independent of blend/depth state and retries partial identities at most once per frame. Log registration stage, resolved handles, rejected pair reason, pipeline fallback and actual recorded custom draw. Wait for the first pending phantom pipeline rather than reverting on pending compile. Native fallback remains on true failure. No actor/save state change. Actual reason on tester device is not yet confirmed; inspect logs for Enhanced Phantom registry, rejected, pipeline fallback and draw recorded. Material identification remains exact pair based, not arbitrary red pixel replacement.

Stage-handle lookup is deduplicated within each scan, partial identities use precomputed sets, urgent rescans are rate limited to 15 frames. Red-channel luminance no longer decreases on bright normalized targets; pale-red secondary channels still retain the red gate. Actual applied draw logs are not a pixel readback.
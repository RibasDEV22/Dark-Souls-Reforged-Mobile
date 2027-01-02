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

## Offline mimic follow-up: full material-mode selection
Re-read the supplied 1.0.0 decompile: FUN_71006e531c (1197005–1197100) maps Phn names to base IDs only. The material setup (761170–761300) resolves the base, adds mode offsets in 0x60 groups and selects +0x10/+0x20/+0x30 variants; the repeated registrations (1188965–1196xxx) cover 0x122–0xa81, and FaceEye registers 0xa82–0xa99 (1196221). Thus discovery of only 0x122–0x131 and 0xa82 missed valid mode variants, independently of online/offline. FUN_7100654690 (1106106–1106117) marks a native-used material ID at +0xc27c; scan expanded registered interval only for those flags, preserve base lookups, exact pair matching and negative controls. Log expanded and used counts. Regression fixture includes mode 0x182, excludes unused 0x192 and preserves conflicting normal-pair exclusion. Native-used flags are material initialization markers, not proof of a visible draw; auxiliary mixed-purpose sets outside these ranges remain excluded pending material provenance. Test on red offline mimic with Ultra and native, compare recorded draw log; no device validation yet.

## V3 targeted selection follow-up
Exact native pair remains mandatory. Allow blended target-0 ghost draws with additional outputs or depth export; the translator modifies only target-0 RGB and preserves the other output registers and depth. Non-blended multi-output/depth-export passes remain native. Red gate responds to weaker red dominance without recoloring neutral pixels. Variant cache version 4. Bounded partial-pair diagnostics expose incomplete material discovery. These are static fixes, not a confirmed device root cause; validate offline red mimic with quality 4, native comparison, and registry/partial/rejected/draw logs. No actor identity or save changes.

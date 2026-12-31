# Reforged Water V1 — research and standalone material

See [Native material pipeline — consolidated research](research/native-material-pipeline.md) for the reusable function atlas, structure offsets, stage selection and validation protocol. Sections below preserve historical implementation states; V2.0 is the latest documented revision.
Status: **experimental native normal-detail integration; full standalone material not bound yet**. No change to existing
gameplay, shadow, post-processing, shaders by default; the opt-in path below requires an exact profile. No game binaries
or original game shader code included.

## Static evidence (Switch 1.0.0 Ghidra C export)
The names below are registration/resource evidence, not shader hashes or callable
replacement offsets. The static image base is 0x7100000000.
- 0x71006e531c registers DS_Water_Reflect / FRPG_Water_Reflect (10),
  DS_Water_Env / FRPG_Water_Env (0x16), WaterWaveSfx (0xb58) and
  WaterWaveSfxMul (0xb59). These numbers are registration arguments, not hashes.
- 0x7100360118 creates a named WaterHeightMap resource.
- 0x7100671a60 has distinct WaterHeightPreZ, WaterQuery, WaterHeight,
  WaterMask and Water cases.
- 0x71001d1ab0 and 0x71001e7ff8 register ImageProcessDownscaleWaterRT and
  ImageProcessLowQualityWater.
- 0x71006471c4 and 0x71006475fc register ShaderConstant_WaterEntity and Seed.
- 0x710045c0e0 registers g_RefractBand, g_WaterWaveHeight, g_WaterColor,
  g_FresnelPow/Bias/Scale/Color and g_WaterFadeBegin.
- 0x71006d5014 references FRPG_Fil_Stretch_Water.

## Material prototype
Inspired by the user's Lite Core PerfectWater ParticleFix v4: two scrolling
normal layers, depth color, distortion guard, shore foam, Fresnel. Uses a
view-dependent Schlick approximation rather than the Unity tangent Z shortcut.
Water normals and foam generated from periodic analytic waves, no third-party
texture or game asset. Run:
    python3 tools/gen_reforged_water_normal.py water_normal.png
Upload texture as linear UNORM, repeat, trilinear mips, never sRGB.
RGBA stores standard encoded normal RGB and foam alpha; shader reconstructs Z.
Use 256x256 initially; 128x128 for reduced memory. Prefer a supported compressed
format only after checking normal fidelity. No GrabPass, no SSR, no new shadow
map, no per-water-body framebuffer copy. The prototype assumes a previously
resolved opaque color and positive linear depth, verified before water.
The cubemap is a verified existing environment resource with mipmaps, not a
new reflection rendering pass. No fake fallback binding; retain original when
any required resource is absent. Clock must wrap at 100 seconds.
Shader is an independent descriptor ABI, not compatible with guest sets yet.
Low 1 normal sample, balanced/high 2; all use 2 depth, 1 scene and 1 cubemap
sample (5 or 6 total explicit texture operations, actual GPU cost unmeasured).
High adds crest foam. Vertex Gerstner displacement deliberately deferred until
mesh density, native height/query and ripple coherence are verified.

## Identification and integration
1. Developer mode > Graphics > Enhanced Rendering > Native Render Profiler.
   Capture the same scene with water visible and then camera facing away
   (same map, lighting, driver, effects). Export both traces. Prefer multiple
   pairs in Firelink, Ash Lake, Darkroot Basin and Blighttown.
2. Run python3 tools/rank_reforged_water_draws.py wet.txt dry.txt.
   Inspect actual producer/consumer targets, FS and VS hashes, output and
   input masks, blend/depth states, and texture views. The ranking alone never
   authorizes replacement. The profiler doesn't dump shader code or constants.
3. Verify a surface-only draw and map each binding, varyings, depth
   convention, material constants, reflection source and UV/time. Keep
   WaterHeight/WaterQuery/Mask, SFX and reflection producers untouched.
   Do not assume a shader hash is invariant across guest builds.
4. Add an allowlist keyed by exact build ID, vertex/fragment pair, resource
   signature, pass state and output ABI; otherwise original translation.
   Integrate at vk_backend.cpp pipeline creation / shader translator path,
   with a versioned pipeline key. Use only resolved read-only attachments
   and existing synchronization; never sample the current writable attachment.
   Preserve original depth/stencil and fog, world color domain, HUD and native
   ripple logic. Compile/validate standalone GLSL with NDK glslc and spirv-val;
   validate descriptors before enabling. The standalone shader is now compiled by the Android shader build but is not bound to the guest draw ABI.
5. A/B test GPU frame time, 1% low, depth edges, particle order, reflection,
   maps, fog, distant aliasing and normal animation on Adreno/Xclipse/Mali.
   No performance claim until measured. Never broadly replace transparent draws.

## Experimental live backend V1.1
Graphics > Reforged Water (no developer pass). Off by default; quality 0/1/2
(low/medium/high), saved independently. Changes queued at the normal frame
boundary; safe boot disables water. The current live variant modifies the
first eligible original RG normal sample only, preserving all other guest
material math and the B/A channels. Low adds no sampling, medium/high add
one sample. The standalone complete water material and procedural texture
are not used in this variant yet; they require explicit descriptor/mesh ABI
mapping. No claims of tested visual replacement.

Exact locally reviewed profiles in Games/Reforged/RuntimeCache/reforged_water_profiles.txt:
one row: full 64-hex guest Build ID, VS hash, FS hash, texture mask, input mask,
constant buffer mask, blend mask (hex numbers), normal slot (decimal), and
literal RG_UNORM_REPEAT. No wildcards. Do not fabricate a profile; verify
the material and normal packing (RG UNORM, repeat, reconstruct Z) via captures.
No verified profile ships yet. Missing/invalid entries or unsupported draw
state use original water, as does variant pipeline compilation/failure.
When enabled, the log reports up to 64 candidate VS/FS pairs per toggle
session, with masks. These are **not confirmed water**. Use wet/dry captures
to distinguish unrelated transparent geometry. The Native Render Profiler
now includes the FS input and cbuffer masks and whether normal enhancement
was applied. Re-toggle to reload a reviewed local profile. Full material,
reflection/refraction, procedural normal upload and GPU validation remain
future integration work; no screenshots or performance measurements yet.

## V1.2 — native registry discovery (experimental, not runtime verified)
Static evidence: 0x6d4ab8 registers shader sets 10..21 and 22..33,
and alternate vertex-stream sets 34..45 and 46..57. The surface rows
(pass 0x14) use vertex index 7 or 8 and pixel indices 9..32. Height
and mask rows use separate vertex indices 9..12. The native tables at
main+0x2316db0 use vertex pointers at +0x10 and pixel pointers at +0xf80;
0x653ad8 reads their handle at +0x28. The registration chain through
0x666d0fc/0x666d124, 0x8965c0, and 0x8a22ec suggests the shared entity
registry. Discovery attempts a bounded read-only resolution through
main+0x2317588, manager +0x30, array +8, then entity +0x18 to the shader
object. Object vtables must match the exact build and the program (+0x20)
must be present in NVN HLE's own registry with the correct stage. The
registry chain is a static hypothesis requiring on-device confirmation;
no arbitrary guest function calls or memory writes. Automatic normal
selection additionally requires exactly one repeat BC5 UNORM slot.
Manual exact profiles still work for other validated encodings.
No matching program or ambiguous binding retains original. This is
not full shader replacement. Log entries distinguish native discovery,
matched surface pair, and queued enhanced draw; GPU appearance still
requires testing. To debug at Frampt, enable Enhanced Water, resume and
export the latest normal log from Games/Reforged/Diagnostics.

## V1.3 — PerfectWater independent planar shader
The live normal-retouch branch has been replaced with a separate SPIR-V fragment
module. It does not sample or execute the game's water fragment shader. It uses
PerfectWater v4's counter-scrolling normals, depth tint, shoreline foam,
foreground refraction rejection and Fresnel, with a new 128² linear RGBA normal/
foam atlas generated once on host and uploaded with 8 filtered levels. Uses
native planar reflection (not an environment cubemap), opaque color and positive
linear eye depth. The original vertex geometry, depth tests and reflection
producer are retained. Full Gerstner geometry displacement is not enabled.
The prior shader registry used graphics+8; static creation paths 0x61f964 and
0x5da0e0 establish graphics+0x10 then object+8 instead. Discovery tests bounded
wrapper candidates against the exact vtable and actual HLE stage registration;
not proven on hardware yet. Discovery logs all native matching pairs before
draw-state guards and logs each original sampled binding.
No confirmed material ABI ships with V1.3. A reviewed local profile is required:
Games/Reforged/RuntimeCache/reforged_water_materials.txt, row format:
fullBuildID VS_HASH FS_HASH reflectionSlot sceneSlot linearDepthSlot uvLocation
reflectionProjectionLocation viewLocation PERFECT_WATER_PLANAR_V1.
Hashes hexadecimal; slots and locations decimal. UV .xy must be stable material
coordinates, reflectionProjection .xy/.w must be normalized reflection UV,
view .x positive eye depth in metres and .y cosine of view angle. These semantics
cannot be deduced safely from an image or a name; verify before making a profile.
Do not invent a row. The live backend remaps SPIR-V bindings and input locations,
validates resource provenance and render state, and keeps the native pipeline as
fallback. No GPU screenshot, real material profile or performance validation yet.

## V1.4 — Vesper Water from LiteCore-Underwater-Audio.zip
Actual provided source is Assets/LiteCore/VesperWater/VesperWater.shader (not
PerfectWater_ParticleFix_v4). Port preserves analytic two-direction swell
slopes, 5m tiling, rotated 1.83x second sample, velocities, distance fade,
Schlick 0.035/0.965, reflection factor 0.72, body tint and premultiplied
composition. Generated RGBA atlas supplies slopes and foam; ZIP lacks _Ripples.
No original fragment shader color is used. Mesh displacement and shoreline
depth/foam are deferred; crest foam, glints and grazing proxy are approximate.
The root registry bug was GuestRangeValid: it only accepts NVN pools and
cannot read main globals or CPU heap. Use bounded /proc/self/mem reads of
module and committed heap, like the runtime reader. Exact native registry
identification remains mandatory. Auto selection considers only reflective
FS indices 9..20 and exactly one eligible distinct, previously GPU-rendered
RGB 2D texture with scene-like aspect. This is provisional, not proof that
the resource is the actual planar reflection. Ambiguity leaves native water.
Optional reviewed reflection slot override: same file
reforged_water_materials.txt, new row fullBuildID VS_HASH FS_HASH reflectionSlot
VESPER_PLANAR_V2. No old 3-resource profile required. Logs report masks,
selected slot and actual queued replacement. Vertex translator emits a spare
varying of float mesh-local vertex position from already-used location 0,
without changing clip position or original varyings; Vulkan limits checked.
Use existing opaque destination with premultiplied alpha; restore original
blend state and original fragment on pipeline failure. No GrabPass or extra
render pass. Screen projection and grazing are approximate until captured.
On-device test and exact binding verification still required.

## V1.5 — activation diagnostics
After enabling water and resuming gameplay, cache/enhanced_water_status.txt is
written atomically every 120 frames. It reports exact build, registry progress,
matched draws, fixed-function guard, reflection candidates, variant creation,
pipeline fallback and replacement draws queued. A queued draw is not proof of
final pixel visibility. The report contains only graphics metadata, not saves.
Discovery now also permits registered NVN pool ranges in addition to CPU heap
and module, and checks the exact end of the module range correctly. A reviewed
exact VS/FS profile can identify a surface even if native registry traversal
fails; automatic selection still requires native reflective identity. Fixed
function depth-write and stencil are retained rather than rejected for identified
surfaces. No broadened heuristic for unrelated materials. Actual runtime evidence
is required before claiming a successful visual replacement.

## V1.6 — persistent shader-set resolution
Device V1.5 report: enabled=1 quality=2, stage=2, wrappers=0, all
subsequent counters zero. The original traversal stops at the temporary
wrapper arrays. 0x6541f0 / 0x654230 explicitly clear these arrays, so their
absence does not imply an absent shader. 0x653ad8/0x653ee8 store the final
material handle in +0x950c + 4*set; 0x654678/0x654690 retrieve it.
0x89d658 copies the per-pass handle rows into the persistent entity:
stride 0x1c, VS +0x20, FS +0x24. Concrete material vtables are
0x1b347d8, 0x1b34978 and base 0x1b614c8. Resolve sets 10..57 and only
pass 0x14, checking the actual paired stage handles rather than forming
a Cartesian product of VS/FS. Reflective groups 10..21, 34..45;
environment groups 22..33, 46..57. The shader stage objects still need
exact vtable and live HLE registration validation. The host test models
the observed empty wrapper arrays with a populated persistent set, and
rejects wrong types, missing stage handles and absent stage programs.
New report includes persistent set counters. Static mapping and synthetic
tests are not evidence of successful runtime resolution or reflection.


## V1.8 — native alternate stage selection
The V1.6 runtime report resolved 48 persistent primary pairs, but no matched
draws were reported. V1.7 moved the matching diagnostics ahead of the shadow
and mode guards; the supplied report predates that change.
Static evidence in the Ghidra export: 0x653ad8 resolves the primary VS/FS
and three optional stage handles from the material tables; 0x89d658 stores
these in each 0x1c-byte persistent row at +0x20/+0x24 and +0x2c/+0x30/+0x34.
0x88a9ac resolves the stage handles to render-state pointers; 0x710cfc
binds the primary or alternate VS (+0x2a80/+0x2a88) and FS
(+0x2a90/+0x2a98/+0x2aa0) via nvnCommandBufferBindProgram. The latter
selects optional programs conditionally. Resolve these exact stage handles
within each registered surface row only; do not combine across materials.
Existing native stage/vtable validation and reflection/ABI guards remain.
Use the original FS metadata consistently for water reflection candidates,
texture slots and varying selection even when Enhanced Shadows is active.
Synthetic tests cover optional slots, wrong stage, and cross-set rejection.
V1.8 status reports alternate handles, resolved handles and extra pairs,
in addition to the V1.7 per-draw diagnostics. No device verification yet:
alternate handles may be absent in a particular scene/build; this change
addresses a confirmed omission, not proof of the runtime root cause.


## V2.0 — layered Vesper material
Device screenshots confirmed V1.9 visually activated at a reported 60 FPS in
the captured scenes, but were flat turquoise and the user reported angle-dependent
native-water reappearance. This is not a comparative benchmark.
V2.0 imports the user-supplied normal maps 199137.jpg (marked surface shape) and
199138.jpg (smooth horizontal waves), both 1536x1536. Lanczos-resampled R/G
fields at 48x48 and 24x24, encoded in six bits per component, are embedded in
vesper_normal_data.h (FNV-1a checksums 9a131ee1 and ac520f24). The packed
128x128 RGBA8 UNORM GPU atlas uses RG for detail XY and BA for broad wave XY;
alpha is no longer foam. Periodic bilinear reconstruction and box-filtered
mips, explicit repeat/trilinear sampling and seven lower mip levels. Texture
storage is about 85 KiB excluding allocator overhead. Source resolution is
deliberately reduced; the uploaded full-resolution JPEGs are not included.
Two samples at low/medium, three at high, plus one when planar reflection is
selected. Independent flow speeds, wave-driven UV distortion, two analytic
swells, bounded grazing estimate from projected local-position derivatives,
muted body color, lower opacity, normal-dependent specular and high-quality
crest accents. Flow/phase clocks close at 1000 seconds. No external engine
dependencies or extra render pass. No verified camera/light ABI, true shoreline
depth, scene refraction or geometric displacement added.
Pending water pipeline compilation is now waited on instead of displaying
the native shader temporarily, only for identified water draws and pending
jobs. This may cause a one-time hitch; hard pipeline failures still fall back
to the original vertex/fragment pair and original blend state. Added
water_compile_waits counter and versioned cache key. This addresses a verified
fallback path but does not prove the reported angle issue is fully resolved.
Tests cover source checksums, separate channels and mip averaging.
Android visual/performance validation remains required.


## V3.0 — four independent water presets
Low/Medium/High/Ultra are 0/1/2/3 in the menu, saved Android config,
live settings and per-draw push constants. Default remains Medium.
Normal reads are 2/3/4/6; optional planar reflection reads are 1/1/3/5.
Ultra has five analytic wave directions, six normal reads, dual GGX lobes,
filtered glints and richer crest foam. All presets use dielectric Fresnel,
with no artificial grazing ceiling, and consistent premultiplied composition.
The linear RG/BA material atlas is 256 square (nine mip levels, about 341 KiB);
original supplied low-resolution field data is retained and RG gains a small
periodic procedural micro-height gradient, not recovered source resolution.
Distance/derivatives reduce shimmer only. Absorption is an optical-path
approximation; no real depth, scene refraction, shoreline foam, caustic
projection, displacement or scene lighting is claimed. Reflection resource
selection and exact surface safety guards are unchanged. The procedural
fallback remains an analytic environment, not scene reflection. Shader cache
revision and diagnostics updated; host checks cover all atlas mip sizes.
Requires Android GPU and in-game visual/performance testing.


## V3.1 — native geometric vertex waves
For exactly identified compatible water surface draws, the NVN translator
intercepts the location-0 Y attribute load before the guest transform.
This is actual mesh-local vertical displacement, not clip-space distortion.
The original XZ varying remains stable for material sampling. The vertex and
fragment share the same frame-latched 1000-second clock and quality value
through the existing 16-byte push range, now visible to both graphics stages.
The two stages use the same five analytic phase parameters; Low/Medium/High/
Ultra use 2/2/3/5 active sine terms with amplitude scales .22/.40/.70/1.0.
Maximum absolute height bounds are .0451/.082/.175/.316 local units.
Only triangle surface modes and depth comparisons other than equal/not equal
or never receive displacement. Native depth/stencil tests and writes are
preserved. A rejected vertex translation or pipeline falls back to the flat
Vesper variant before falling back to the native material. The diagnostics
count queued displaced/flat draws and wave-specific failures separately.
No tessellation or new vertices, physics, water height mask or shadow pass
changes. Mesh density, coordinate alignment between tiles, pre-existing
water depth masks, and visual/performance results require device validation.


## V3.2 — stabilize material replacement during camera movement
The previous 30-frame registry refresh replaced all exact shader identities
with the current snapshot, losing valid pairs during transient material unload.
Retain previously resolved exact pairs for the same running build/toggle session,
resolve primary and alternate handles independently within each verified row,
and request an early refresh once per frame for a partial identity. Partial
matches alone never authorize substitution. Reflection binding is sticky per
exact shader pair while the previously selected resource remains valid.
The independent fragment now advertises only its true normal and optional
reflection bindings; it no longer uploads or samples unused guest texture/UBO
slots that can alias a render target and cancel the water draw. The pending
color clear is no longer a replacement veto: render-pass initialization owns it.
If reflection module, resource or pipeline selection fails, retry procedural
Vesper; if vertex displacement fails, keep flat Vesper. Native fallback is
last resort and rebuilds descriptors using native metadata rather than reusing
the independent layout. Existing exact identity, output/depth/alpha and vertex
ABI guards remain. Depth-equality and software-depth paths are not broadened.
Diagnostics expose retained pairs and reflection/resource retries. Device
validation remains necessary; no claim that every possible native pass is covered.


## V3.3 — independent depth-compatible material selection
V3.2 still excluded any surface using the renderer's software depth-test
workaround, and reserved unused original fragment slots. V3.3 builds four
independent fragment variants (planar/procedural, fixed/software depth).
Software depth uses the existing copied depth at binding 63 and preserves
its native comparison using a packed quality/depth-function push value.
The underlying original fragment ABI is checked without the injected
software-depth discard. The normal slot now avoids only actual Vesper
bindings; the extra varying avoids original VS outputs. Half-float XYZ/XYZW
position formats are accepted. Exact identity and native fragment output
safety checks remain. Color-writing surfaces need not have depth testing
enabled, but still need compatible attachments. Identified water bypasses
skip_hidden and skip_prepass heuristics. Geometric displacement remains flat
on software-depth draws to avoid fighting the copied native depth.
Diagnostics count queued software-depth replacements. No change to the
four preset values, reflection shader appearance or material atlas.
Still requires an on-device capture to identify any remaining unmatched
surface passes or driver failures. Never substitute arbitrary transparent draws.


## V3.4 — mesh-relative waves and native reflection candidates
Device report: V3.1 raw local-Y displacement could shift an entire surface or
make faces disappear; the magnitude of the model transform is not known.
The renderer now samples at most 192 actual indexed/nonindexed vertices,
requires a valid two-dimensional XYZ float/half-float field with at least
nine distinct indices and interior samples, and uses per-draw XZ bounds.
Boundary-only or unsupported geometry stays flat with the Vesper material.
The vertex translator replays only single-exit, side-effect-free straight-line
programs: first native projection, then mesh-relative displaced Y. The projected
XY delta is limited to 1.25/2.25/3.5/5.5 pixels per preset, and native Z/W are
preserved to avoid conflict with the original depth pass. This is bounded
projected mesh deformation using the native transform, not full world-space
wave physics or tessellation. Rectangle-edge taper limits tile cracks. The
native vertex variant remains the fallback on incompatible programs.
All main graphics push ranges are now 32 bytes (first 16 unchanged); post
pipelines are untouched. Native map reflection selection accepts smaller or
non-scene-aspect GPU-rendered color targets for identified reflective water,
prioritizes a unique scene-aspect candidate, and retains a valid previous slot.
Ambiguous resources still use procedural Vesper; cube maps and exact planar
projection semantics are not verified. Additional counters distinguish coarse
meshes and actual queued planar reflection variants. Requires device testing.


## V3.5–3.8 — visibility and composition stabilization
The V3.5 report recorded 3855/3855 identified surface draws queued, with zero
pipeline failures and zero displaced vertex draws. V3.6 recorded 1153/1153,
30 software-depth draws, late_depth disabled, and no selected native reflection.
The two observed fragment hashes were 4d1d80bbd7e0c7b5 and 50187202f97cd66c;
both had candidate mask 0x5, which is ambiguous (slots 0 and 2). Queuing alone
is not evidence that pixels survive rasterization, depth, or later composition.

* V3.5–3.6: urgent registry refresh no longer blocked by the periodic scan;
  preserve flat geometry for depth-sensitive passes; reflection texel footprint,
  screen-relative distortion, clamp sampling; require current depth snapshots.
* V3.7: exclude independent water from opaque load skipping, HUD boxing and
  adaptive coarse shading. Sample GPU visibility, report candidate producer
  shader/size/format. Queries never contribute to skip_hidden training.
* V3.8: scale projected derivatives before computing the Jacobian, guard
  nonfinite normals and color, blend geometric and micro-normal Fresnel to
  reduce abrupt body-color loss, and transition native reflection edges to the
  analytic environment. Four quality presets and the original packed atlas
  remain unchanged. The reflection cache now retains slot and actual image
  serial; a reused slot with a different image must be evaluated again.
  Sample hardware and software depth separately (at most two queries/frame).

No arbitrary slot override, global depth-test disable, or displacement on
incompatible depth passes. Native projection semantics and the original
reported disappearance remain unverified on-device; zero native reflection
selection in V3.6 is not evidence of a missing shader. GPU visibility can
include legitimately occluded draws and does not prove final color survives.


## V3.9 — targeted depth and reflection experiment
V3.8 device report: 6699/6699 exact surface draws queued, 6594 visible
queries and 104 zero queries (all hardware), 516 software queries visible,
no unavailable queries. These are accumulated samples, not a frame-level
proof of the disappearing-water cause. Prefer current copied depth for
identified Vesper draws with read-only LEQUAL depth, no stencil or polygon
bias, and compatible single-level/layer sampled depth. Preserve hardware
fallback on resource/pipeline failure; unrelated draws are unchanged.
Extra copies may increase GPU cost; compare FPS and copy count on device.
For VS 4c6718d0693d2a7f and FS 4d1d80bbd7e0c7b5, 50187202f97cd66c,
d8e9715d0caeb234, prefer slot 2 only when the existing guards pass and its
observed producer is 03cba9f22b709fec with NVN format 37. This is a provisional
producer-based preference, not verified reflection projection semantics;
ambiguous other resources continue to follow the normal conservative policy.
The report records the last 360 frames, including zero queued draws and
asynchronous hardware/software query results correlated by frame number.
Device reproduction, compilation and performance remain to be validated.


## V3.10 — isolated depth snapshots and recorder accounting
The Vesper software path now uses a separate image from the generic and
late-depth snapshots. Copy the depth aspect only with vkCmdCopyImage,
matching formats and a single mip/layer. Never blit depth/stencil together.
Cache by source image serial, source content revision and presentation frame;
clear, depth-writing draws and generic depth copies invalidate the revision.
Keep the native hardware Vesper route if the forced software module, image,
view or pipeline is unavailable. Other effects retain the generic path.
The provisional reflection producer preference now requires a same-frame
producer; clear, discarded attachment loads and copies invalidate provenance.
A sticky binding must match slot, image serial and producer. Recorder counters
separately report recorded commands and descriptor allocation drops (lifetime
counts, asynchronous with the render-thread queue). Snapshot cache hit counts
help assess additional copy cost. These changes address concrete code paths;
no device validation or proof of the original flicker root cause yet.


## V4.0 — adaptive surface and scene response

The original four presets remain user-controlled ceilings. The fragment
shader now fades unresolved wave bands based on projected local-position
derivatives and skips optional normal reads once their contribution reaches
zero. Explicit texture gradients include a bounded current-warp derivative
and remain valid across the adaptive branches. Near surfaces retain up to
2/3/4/6 normal reads; smooth distant surfaces can use fewer (including
skipping the base samples if their bands are no longer resolvable).
Roughness increases with unresolved normal variance; High/Ultra use a
bounded symmetric reflection filter, with the additional Ultra axis faded
out at distance. Single reflection tap is retained when filtering is not
useful. More coherent current-driven ripple advection, crest interference
and broken surface-foam patterns are purely visual, with no new textures,
draws, scene copies or passes.

When a native planar image is actually selected, its sampled luminance
and bounded chroma modulate body tint, foam and approximate specular energy.
The original conservative procedural fallback remains valid for surfaces
without a proven reflection resource. This is ambient response inferred
from the image, not native light probes or world-space lighting.

When the existing adaptive-output controller enters its constrained state
(1.5s over budget, 6s below recovery threshold), Vesper reduces the optional
fragment detail tier by one without altering stored quality preferences.
A fractional 0.5 flag in the existing quality push value preserves the
integer priority/depth ABI and all vertex threshold comparisons; no new
descriptor bindings or push byte range. The frame diagnostic reports
whether the adaptive detail budget is full or constrained. Shader cache
variant bumped. Original exact surface, depth and reflection guards remain.

Validation: all four GLSL permutations (planar/procedural and native/software
depth) compiled for Vulkan 1.1 using shaderc. Native host water unit tests
passed including all quality/depth/budget combinations and vertex thresholds.
Full Android/desktop compilation, appearance and GPU performance on hardware
are not yet verified. No actual player wakes, collision/physics, water depth,
shoreline foam, refraction or scene light-probe ABI are introduced; these
require verified native inputs, not screen-depth guesses.


## V4.1 — native material inheritance

The independent V4.0 shader remains a compatibility path. For identified
surfaces with a full single RGBA output, the preferred variant now executes
the native fragment shader (including original textures, buffers, reflection
and refraction equations, fog, Fresnel and material parameters), preserving
its original alpha output, blend enable and blend factors. No guessed
g_WaterColor/Fresnel/entity constant offsets. The native color is the base;
Vesper adds one packed RG/BA normal-atlas read at an unused native texture
binding and a mesh-local varying absent from both original stage masks.
A bounded neutral luminance modulation (±16% maximum) retains native
hue and responds to the existing quality/budget push constants. Explicit
LOD uses clip W as an approximate distance proxy, so native branching does
not create undefined implicit derivatives in the injected EXIT. This is a
material detail overlay, not a replacement of native reflection projection
or the original normal sampler. Native alpha is not multiplied or overwritten.

The full independent Vesper shader remains available when the hybrid ABI
does not match or native texture feedback/resources cannot be used. Native
blend settings apply only to the hybrid, independent premultiplied blend
only to the independent route. Preserve the existing depth safeguards
and reject a forced software-depth slot collision with native resources.
If the hybrid pipeline fails, retry the original shader with original
descriptors and render states. Diagnostic reports native-material draw
and rejection counts separately from independent planar/procedural draws.
No new render pass, copy, original shader asset or guessed native constant
binding introduced. The hybrid retains the original shader workload plus
one atlas read, so performance relative to the independent V4.0 shader
must be measured rather than assumed.

Host tests: water slot/varying collision checks and all earlier policy
tests; synthetic native GLSL-equivalent SPIR-V translation checks (full
RGBA, software depth, and negative alpha-test/partial-output cases).
Translator compiled with g++ locally. Full app build, SPIR-V driver
validation and in-game visuals/performance are pending.

The Vesper Shader Engine module-cache key and metadata schema are versioned
alongside this translator option. Older journals are invalidated rather than
replaying a cached module without the native-material marker; cache round-trip
tests include the new marker.

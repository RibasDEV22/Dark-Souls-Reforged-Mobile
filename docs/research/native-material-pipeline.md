# Native material pipeline — Switch 1.0.0
Research reference for DSRM, 2026-12-06. Scope: water and reusable material discovery. Consolidated from the existing Ghidra research notes and implementation; not a new independent disassembly verification. No original binary or shader bytecode included.

## Build and address conventions
ARM64, static image base 0x7100000000. Build ID: 5A797A3A5DA6C4F3468CB7C84E4DDE6300000000000000000000000000000000. Function and vtable values below are module-relative unless explicitly stated. Never reuse them for another build without verification.

## Function atlas
| RVA | Observed role in research |
|---|---|
| 0x6e531c | Registers water reflective/environment families and wave SFX |
| 0x6d4ab8 | Registers water shader-set groups |
| 0x360118 | WaterHeightMap resource |
| 0x671a60 | Separate WaterHeightPreZ, WaterQuery, WaterHeight, WaterMask, Water cases |
| 0x1d1ab0 / 0x1e7ff8 | DownscaleWaterRT / LowQualityWater image processing |
| 0x6471c4 / 0x6475fc | WaterEntity and Seed shader constants |
| 0x45c0e0 | Refraction, wave height, color, Fresnel and fade constants |
| 0x6d5014 | FRPG_Fil_Stretch_Water reference |
| 0x61f964 / 0x5da0e0 | Vertex/fragment creation paths |
| 0x66d124 | Graphics registry access |
| 0x896494 / 0x8965c0 | Stage object creation path |
| 0x653ad8 / 0x653ee8 | Final material handle storage |
| 0x654678 / 0x654690 | Final material handle retrieval |
| 0x6541f0 / 0x654230 | Temporary wrapper array clearing |
| 0x6327e0 / 0x6332bc | Concrete material entity types |
| 0x89d658 | Persistent per-pass row copy |
| 0x88a9ac | Resolve stage handles into render-state pointers |
| 0x710cfc | Conditional program selection and nvnCommandBufferBindProgram |

## Data structures
- main+0x2316db0: material global pointer. Temporary VS array +0x10, FS array +0xf80; wrapper handle +0x28. These arrays may be cleared after initialization.
- Persistent material handle: materials+0x950c+4*set.
- main+0x2317588: graphics global pointer. Current resolver follows graphics+0x10 -> registry+8 -> context dereference -> system+0x30 -> manager; table at manager+8, capacity at manager+0x18.
- Handle validity: high bit set, low 24-bit index within capacity; table entries are 8-byte pointers. This is the current implementation, not a complete generation/lifetime model.
- Material vtables: main+0x1b347d8, +0x1b34978, +0x1b614c8.
- Stage vtables: VS main+0x1b3fca0; FS main+0x1b3fce8. Resolver checks entity and pointers at +0x18/+0x10/+8; NVN program at object+0x20 must exist in HLE registry and match stage.

### Persistent pass row
Stride 0x1c; offsets relative to entity plus pass*stride:
| Offset | Field |
|---|---|
| +0x20 | Primary VS handle |
| +0x24 | Primary FS handle |
| +0x28 | Float threshold (interpretation from static research) |
| +0x2c | Optional VS handle |
| +0x30 | Optional FS handle |
| +0x34 | Conditional FS handle |

### Render state
| Offset | Program |
|---|---|
| +0x2a80 | Primary VS |
| +0x2a88 | Alternate VS |
| +0x2a90 | Primary FS |
| +0x2a98 | Alternate FS |
| +0x2aa0 | Conditional FS |

The game can bind alternatives rather than primary stages. A material registry is not equivalent to the actual draw stream. V1.8 enumerates candidate combinations within a single surface row only. The exact conditional truth table is not yet established; not every combination is necessarily reachable.

## Water-specific mapping
Surface pass 0x14; primary VS indices 7/8, FS indices 9..32. Height/mask use separate VS indices 9..12. Reflective sets 10..21 and 34..45; environment sets 22..33 and 46..57. Preserve native height, query, mask, wave SFX and reflection producers. Registration IDs are not shader hashes.

## Failure history and fixes
- V1.4: GuestRangeValid covers NVN pools, not all CPU heap/module data; bounded self-memory reads introduced.
- V1.5 device report: stage 2, wrappers 0, subsequent counters 0. Temporary arrays were unsuitable for persistent discovery.
- V1.6: persistent sets resolved; recorded report had 48 primary pairs and zero matched draws.
- V1.7: moved matching ahead of shadow/mode guards; added partial-pair and guard diagnostics.
- V1.8: optional stages added; original fragment metadata used consistently for reflection and ABI selection even with shadow variant active. This fixes a static omission, not yet a proven runtime root cause.

## Reusable integration protocol
Resolve exact build and persistent material/pass identity; verify stage object and live NVN registry; observe actual bound pairs before filtering; correlate wet/dry or material-specific captures; verify texture provenance and varyings; preserve fixed-function state and unrelated passes; retain native fallback on ambiguity or pipeline failure. Do not generalize water pass IDs or offsets to unrelated material families without evidence.

## Diagnostic interpretation
Games/Reforged/RuntimeCache/enhanced_water_status.txt (every 120 frames while enabled): registry counters -> alternate handles/resolved/extra pairs -> observed draws -> native matches -> mode eligibility -> guard passes -> reflection selection -> variant creation -> queued replacements. Partial VS/FS matches are diagnostic only. A queued draw is not proof of visible pixels. Reflection auto-selection is provisional; a unique eligible RGB render target does not prove planar reflection semantics.

## Remaining validation
Confirm actual alternate handles and bound pairs on device, exact conditional selection rules, reflection slot semantics, vertex coordinate space, depth convention, shoreline foam, fog, and performance across Xclipse/Adreno/Mali. Test synthetic fixtures separately from real hardware. Do not claim successful visual replacement or FPS gains until measured.

## Implementation references
- [Water research and material history](../reforged-water.md)
- [Native registry](../../src/hle/nvn/reforged_water/native_registry.h)
- [Vulkan backend](../../src/hle/nvn/vk_backend.cpp)
- [Regression tests](../../tests/reforged_water_tests.cpp)
- V1.8 implementation commits: cd911c5e298831e50169cb4818b3e2c976fb9b13, cf3283ec13fa5d69a9d93a267e1f079354a62f2d, a58aa8de41e61849e2e191892bfc9724462f7aaa.

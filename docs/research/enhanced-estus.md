# Enhanced Estus — research foundation (not enabled)

## Verified native evidence (Switch 1.0.0)

The provided Ghidra C/XML exports use image base 0x7100000000 and the same WorldChrMan slot (main+0x22cf620) as the existing exact 1.0.0 player profile. The debug function main+0x3285a0 cases 1–4 reads the action context via actor+0x48 -> component+0x40:

| Offset in action context | Observed native debug meaning |
| --- | --- |
| 0x194 bit 1 | step animation cancellation |
| 0x98 bit 5 | movement-input animation cancellation |
| 0x1d6 bit 0 | airborne swing |
| 0x1d8 byte | ladder status |

main+0x2ea108 checks ladder status against -1 (0xff). main+0x24b08 reads the signed byte. The ladder substate values, actual idle climb states, Estus item admission, and root-motion blending have not been established. The raw flag is not sufficient to allow an item. No runtime write or guest call is introduced.

The existing player-reader diagnostic now reports these values with heap range checks and repeated reads; it refuses unstable readings. This is observational, not a synchronized frame snapshot.

## Correct implementation boundary

DS1 action ESD controls player state transitions, including ladders and item actions. The PC mod Simple Estus Walking identifies c0000.esd.dcx and c0000.anibnd.dcx as modified assets. PC mods are evidence of feasibility, not compatible Switch patches. The supplied executable exports do not include those game's original action/animation assets. Obtain the matching Switch 1.0.0 assets from a local game extraction and inspect the ESD and TAE/animation data before any behavioral patch.

References:
- https://soulsmodding.wikidot.com/format:esd
- https://www.nexusmods.com/darksoulsremastered/mods/1519

## Required behavior and acceptance gates

- Use the original Estus admission, consumption, event timing, and health effect exactly once. Do not change HP, inventory, animation speed, or ladder flags directly.
- Ground: permit slow locomotion on the lower body while the original use animation runs on the upper body; disable sprint during the actual native use state. Preserve direction and allow stopping. Restore native movement on completion or interruption, including a death, warp, menu transition, or actor replacement. Do not use a fixed timer to infer the end of use.
- Ladder: only admit from positively mapped stationary attached states. Keep attachment, facing, collision and one-hand support; do not admit while climbing, sliding, mounting, dismounting, or falling. Require a compatible animation and original item event. If not verified, keep native restriction.
- Other items and other actors remain unchanged. Keep existing cancellation, stamina, item count, and restrictions. Do not add invulnerability.
- Require an exact build and exact asset revision. Reject mismatches. Keep a reversible feature switch before public activation; never silently substitute PC assets.
- Multiplayer: verify on host and client with the same gameplay revision. Confirm native replicated clip/position, interruption, heal exactly once and one charge consumption. Test repeated button presses, zero charges, full HP (preserve native behavior), running and stopping, ladder boundaries, incoming damage, death, loading and reconnection. Measure frame pacing at 30/60 fps. A synthetic reader test does not demonstrate gameplay behavior.

Status: diagnostic + test coverage only. Movement and ladder Estus remain disabled until the original state and animation assets are verified.

## Switch resource loader and follow-up capture

The current exports show main+0x2f2ea4 loading the player-specific virtual resource `chresdpatch:/c0000.esd` through main+0x1b44dc. The same function loads `chranibnd:/c0000_a00_lo.anibnd`, `_md`, `_hi`, `c0000_a0x.anibnd` through `c0000_a9x.anibnd`, and `chranibnd_dlc:/c0000_dlc.anibnd` (C lines 504517–504562). These are virtual paths, not necessarily loose disk filenames. main+0x2f4f10 also checks `chr:/c0000.chrbnd` and `chranibnd:/c0000.anibnd`. The executable mounts dvdbnd0 through dvdbnd3 (C lines 1121942–1121949). Obtain only the local matching Switch files; do not infer PC asset compatibility or overwrite original archives.

The native player-dependent routine at C lines 78937–78947 distinguishes raw ladder values 6 and 7 using (raw & 0xfe) == 6. This is not proof that either is idle. The general predicate main+0x2ea108 also has an alternate virtual-call-dependent branch, so the byte is not a universal predicate for every character type.

The developer action probe now brackets animation/transform observation with the two existing action reads and reports upperNative and lowerNative as directly resolved clip IDs (-1 = unresolved), without substituting recent locomotion. ladderPair67 is only a branch observation. The probe remains non-atomic, read-only and diagnostic; no additional polling, guest calls or gameplay writes are introduced.

Capture protocol: collect successive developer samples for ground idle, slow walk, run, original stationary Estus (start/end), ladder mount, attached idle, climbing up/down, slide, dismount, and interruption. Record both native layer IDs and ladderRaw. Repeat on a second ladder and both directions. Use the original ESD/TAE to corroborate the transitions; raw flags or clip IDs alone cannot authorize the feature. A candidate asset patch must keep native item validation and event timing, never force HP, never detach the player to drink, and must fail closed for unverified animation combinations. Walking Estus and ladder Estus must be enabled independently only after their respective tests pass.

## Developer laboratory

Developer mode → Enhanced Estus · Experimental opens separate offline walk and ladder observation sessions. Captures retain at most 120 published samples and stop on background, room entry or developer revocation. Copy investigation reports native action lines and local resource candidates. No gameplay activation is advertised or implemented: the ESD/TAE transition and exact compatible assets are still missing. The local RomFS probe checks loose candidate paths and the existing BHD5 layout independently across dvdbnd0–3, without extracting or modifying game assets. A hash match is only a candidate, not proof of identity. Unknown formats and out-of-bounds archive slices are refused. Tests include malformed headers, archive 3 discovery, bounds and capture size. The probe is on demand, not part of startup or the render loop.

## Follow-up: actual local ESD acquisition

External DS1 action-state reference (not confirmed for Switch): 16–19 are the Estus start/empty/sip/end group and 243–244 are ladder idle. Source: https://www.soulsmodding.com/doku.php?id=format:esd-state-list . These IDs are not raw ladder bytes or clip IDs. The native export does not contain the ESD graph. The developer lab can now export a bounded local candidate ESD, including supported DCX/DFLT decoding, from loose files or dvdbnd0–3 to the app-specific external files directory, without touching original archives or save data. Conflicting decoded candidates are rejected. Header checks are not proof of identity. The gameplay patch remains unimplemented: developer authorization is not the missing prerequisite, the actual player state graph and matching animation events are.

## Frame-source capture correction

A user report found all 16 candidate player assets in dvdbnd0 but 120/120 action samples had no native context. The earlier worker depended on /proc/self/mem and discarded missing-line diagnostics. The existing developer-only world-diagnostics frame hook now publishes a separate Enhanced Estus frame line from the exact-build validated local actor/controller, at the existing 100 ms cadence. No new hook, guest calls or gameplay writes. Reject multiplayer, transitions, dead/invalid actor, invalid controller ownership and unstable action reads. Java prefers the valid frame line, falls back to a valid worker line, and retains actual failure context otherwise; reports count valid samples separately. Actual device validation remains pending.

## Experimental walking implementation

A real developer/offline toggle now installs a scoped native TAE switch-case redirect for the exact Switch 1.0.0 executable. XML names cases 0x59/0x5a/0x5b at 0x2ee8b0/0x2ee8bc/0x2ee8c8. Community DS1 TAE documentation identifies 89 as movement lock, 90 as slow walk and 91 as no sprint. Installation requires matching load/ORR/shared-store branch forms in the loaded executable; unverified instructions reject the hook. The veneer keeps the native code path except for the current local controller and candidate Estus ESD states 16/18/19, when it redirects to the actual native slow-walk case. No new heal, item deduction, animation injection or position writes. Ownership is published only around the original frame and cleared on exit, network entry or access revocation. This is an experimental change to the movement event, not a validated full walking animation/ESD implementation; the device may reject the hook or remain stationary if the state graph independently blocks locomotion. Ladder Estus remains unimplemented.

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

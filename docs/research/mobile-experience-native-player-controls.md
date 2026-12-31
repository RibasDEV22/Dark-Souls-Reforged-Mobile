# Mobile Experience — native player controls

## Goal

Replace the touch overlay's dependency on virtual Nintendo controller controls with a DSRM-owned touch input layer that invokes the game's own player-control behavior. The game must continue to own movement, stamina, collision, locomotion, combat admission, animation transitions, inventory rules and action timing. Do not reimplement those systems or write player transforms to simulate movement.

The physical gamepad path remains intact. The existing right-side touch camera gesture is a separate input path and is not part of this migration.

## Current path (confirmed in source)

### Movement joystick

`TouchControls.java` computes a normalized left-stick vector from the fixed character joystick and passes it as `lx/ly` to `nativeState()`.

The JNI bridge in `android_main.cpp` forwards the values to `dsr::input::SetTouch()`. `hid.cpp::GetPad()` merges those touch axes into the physical `PadState`, and `FillNpad()` exposes the merged result through `nn::hid::NpadState`.

Therefore the character joystick currently reaches the game as a virtual Npad left stick. This is the dependency that the Mobile Experience migration must remove.

### Camera

The right-side touch camera path produces `rx/ry`. Swipe camera mode has a separate game-side hook and uses action-vector indices 18/19. Keep this path unchanged while replacing character movement input.

### Buttons

The six touch actions currently become virtual Npad button bits. The attack press-duration logic distinguishes light and heavy intent, but both still enter through the current touch-button/HID path. This is not yet a direct native player-action implementation.

## Native input evidence (Switch 1.0.0)

The native game already has an action-vector pipeline that is useful for discovery:

- `main+0x821690`: input-map entry getter (channel, paired channel, dead zone, threshold, scale and maximum).
- `main+0x821218`: logical action-map entry getter.
- `main+0x69a058`: stick-vector consumer. It reads two mapped float action values and applies the game's radial dead zone / normalization. Existing DSRM code identifies pair 18/19 as the camera vector.

These are known from the existing swipe-camera implementation and are not yet proof of the player-movement pair or a direct player-character call ABI.

The game-side player reader also exposes a separate chain:
`WorldChrMan` slot `main+0x22cf620` → local player → actor component (`actor+0x48`) → animation/action context (`component+0x40`). The observed context fields documented in `enhanced-estus.md` are animation cancellation and ladder-state observations. They must not be confused with the mapped input-action array.

## Discovery probe

The `StickVector` hook now emits bounded diagnostics under the `native-input` tag for active non-camera action-vector pairs. It:

- ignores the already identified camera pair 18/19;
- logs only finite, non-zero vectors;
- rate-limits each pair to one message per second;
- retains at most 12 candidate pairs;
- does not change any input value or guest memory.

This should identify candidate logical vectors during controlled gameplay movement. It is an observation step only; it does not redirect touch movement yet.

## Next implementation gates

1. Record the action-vector candidates while standing still, walking in each direction, sprinting, changing direction, and releasing the joystick. Correlate the pair with the character only; reject menu/camera/other consumers.
2. Identify the native player-input owner and the exact function/consumer that accepts the movement intent. Verify its arguments, object lifetime, thread/frame context and interruption behavior from the matching Switch 1.0.0 executable.
3. Map the six button intents to the game's native action entry points or native action-state interface. Preserve the original state machine and edge/hold semantics.
4. Add an isolated touch-native route. The physical controller continues through Npad; touch gameplay must not be merged into Npad once the native route is validated.
5. Require exact build identity and instruction/pointer checks. Unknown builds, stale player objects, menus, loading, pause and transitions must reject native commands safely.
6. Add tests for the pure touch intent/edge policy, then build. Device testing is required before claiming that native movement or actions work.

## Current status

- Confirmed: touch joystick still flows through virtual Npad.
- Confirmed: camera touch is separately implemented.
- Added: non-invasive native action-vector discovery logs.
- Not done: direct player movement calls, direct button action calls, Npad bypass for touch gameplay, build validation or device testing.

Do not implement a speculative position write, guessed action index, guessed function offset, or unverified guest-call signature to make the feature appear complete.

## Ghidra export availability

The Library currently exposes the 123 MB `main.xml` export, but a search for the matching `main.c` pseudocode export did not find it, and there are no code attachments in the current conversation. The XML confirms function metadata for the 1.0.0 action-map getter (`main+0x821218`) and stick-vector consumer (`main+0x69a058`), including their parameter signatures. It does not provide the decompiled function bodies needed to establish the native player input consumer or a safe direct-call ABI.

Do not treat the metadata signature of the vector getter as a player-control function signature. The next static-analysis step needs the matching `main.c` export (or equivalent Ghidra function decompilation) for the same NSO/build, plus runtime correlation of the instrumented vector candidates.

## Updated Ghidra evidence (uploaded matching exports)

The matching `main.c` pseudocode export is now available and has been inspected alongside `main.xml`. This supersedes the earlier availability note above: the earlier search did not locate the pseudocode file, but the user has now supplied it.

Relevant confirmed pseudocode:

- `main+0x6908e0` (`FUN_71006908e0`) reads a pair of float channels from the action-value array and normalizes the vector using the game's 0.37 radial dead zone.
- Its observed callers request pairs `0x11/0x10` and `0x12/0x13`; another caller requests `0x14/0x15`. These are consumers of mapped analog values, not proof that any pair is the local player's movement vector. The 18/19 camera pair used by the existing hook remains separately identified in DSRM.
- `main+0x821218` (`FUN_7100821218`) copies a seven-field logical action-map entry from a table with 0x1c-byte entries. It is a map getter, not an action dispatcher.
- The string/AI-goal factory at `main+0x34cac` contains labels `Guard` (ID 0x835), `Parry` (0x841), and `CommonAttack` (0x898). These are constructed AI/behavior goal objects. They must not be called as if they were player input functions.
- The nearby Npad polling code uses Nintendo HID state types and Nintendo Npad style sets. It confirms the original Switch input path, but does not establish a native player-action call ABI.

### Consequence for implementation

Do not translate Xbox button names or layouts into DSRM. Keep all touch intents expressed with the game's Nintendo Switch semantics and the existing `nn::hid` bit definitions only while the legacy Npad path is in use. For the native route, each touch intent (movement, light/heavy attack, dodge/run, interact, quick item, guard, parry, lock-on and item cycling) still needs its actual player-side consumer and verified call context identified. The AI-goal labels above are explicitly excluded.

The supplied `main.gzf` is a Ghidra project artifact; the decompiled `main.c` and metadata `main.xml` provide the directly inspected evidence recorded here. No speculative player function call or guessed action index was added. No build or device test was run.

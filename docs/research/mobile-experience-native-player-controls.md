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
- Added: a Switch 1.0.0-only logical-action bit observer at `main+0x69a240`; it mirrors the game's bit test and logs both `down` and `up` transitions for each queried index. This is source-level instrumentation only until built and device-tested.
- Not done: direct player movement calls, direct button action calls, Npad bypass for touch gameplay, build validation or device testing.

Do not implement a speculative position write, guessed action index, guessed function offset, or unverified guest-call signature to make the feature appear complete.

## Ghidra export availability

The matching `main.c`, `main.xml` and `main.gzf` exports were supplied in the earlier investigation session. The `main.c` pseudocode and XML metadata were inspected together; the relevant findings are recorded below. The Ghidra project archive itself was not opened in this pass. Do not treat the metadata signature of the vector getter as a player-control function signature. Any further static-analysis claim must be checked against the same Switch 1.0.0 NSO/build.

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


## Logical button-state evidence (Switch 1.0.0)

The matching `main.c` export also identifies a generic logical-action bit query:

- `main+0x69a240` (`FUN_710069a240`) accepts an input-context pointer and an unsigned action index, then returns the selected bit from a 32-bit-word bitset. Its decompiled logic is equivalent to:

  ```cpp
  bool active = (words[index >> 5] & (1u << (index & 31))) != 0;
  ```

- This is a state getter, not a command dispatcher. The bit index alone does not identify an action name or prove a player-control entry point.
- The decompilation shows wrapper functions querying indices in groups including `0x3B–0x45`, `0x4C–0x5C`, `0x69–0x70` and `0x71–0x84`. Many wrappers also check global input-enable flags, menu/world state, or other conditions before returning a value. These numeric IDs must not be assigned labels such as attack, dodge, interact or parry without runtime correlation.
- `FUN_7100691d4c` can substitute random results for a subset of IDs when the game's “Randomize play input” flag is enabled. Any future diagnostic correlation must therefore be done with that mode off.
- `FUN_7100691e2c` sums the logical bits `0x69–0x70`. Its caller `FUN_7100318900` also reads the analog vector pair `0x14/0x15` and applies magnitude thresholds. The evidence does not identify this combination as the player's movement input; it remains an unidentified input-consumer path.
- The vector pair `0x11/0x10` is also consumed by separate helpers, but neither that pair nor `0x14/0x15` is confirmed as the character movement joystick. Keep the camera's existing `0x12/0x13` (18/19) route independent.

### Nintendo HID mapping currently implemented by DSRM

The current `src/hle/input.h` enum matches the Nintendo `nn::hid::NpadButton` bit positions. It defines A/B/X/Y at bits 0–3; left/right stick press at 4–5; L/R at 6–7; ZL/ZR at 8–9; Plus/Minus at 10–11; and Left/Up/Right/Down at 12–15. `hid.cpp::FillNpad()` then reports the merged state through the Nintendo Npad state layout.

Those are Nintendo button bit definitions for the existing Npad transport. They are **not** a proven mapping from Npad buttons to the decompiled logical-action indices above. Do not convert them to Xbox labels or assume the action IDs follow their bit values. The physical `SetPad()` input path must remain intact while a separate touch-native path is developed.

### Diagnostic hook status

`src/runtime/hooks.cpp` now contains `NativeLogicalActionBit` and `InstallNativeActionObserver`. The observer is gated by the 1.0.0 full Build ID `5a797a3a5da6c4f3468cb7c84e4dde6300000000000000000000000000000000` and targets `main+0x69a240`. It mirrors the decompiled bitset read, returns the same boolean, and logs each logical index's `down`/`up` state transition through `0xff`. It does not set bits, inject input, or call gameplay actions. The hook is not installed on other game builds.

This is a full-function replacement via the existing `Module::HookFunction` mechanism, not a call-site redirect and not the `StickVector` prologue hook. The uploaded XML gives the function entry, 0x28-byte range and AAPCS64 argument types; the hook's safety therefore depends on the exact Switch 1.0.0 Build ID matching the supplied Ghidra export. The function's original bytes are not checked at runtime. A mismatch in build identity skips installation.

No player-control function, semantic action-index mapping, or safe guest-call ABI has been established. This observer still needs a successful build and controlled device testing before its runtime logs can be relied on. Direct touch-native movement/actions, Npad bypass for touch gameplay, build validation and device testing remain unfinished.


## Follow-up: classify the logical-action wrappers

A second pass over the direct callers of `FUN_710069a240` corrects an earlier broad grouping: the IDs are queried by multiple small wrappers, not by one central `FUN_710068c544` dispatcher. `FUN_710068c544` is unrelated graphics initialization and must not be treated as a player-input function.

Examples from the decompilation:

- `FUN_7100690b98`, `FUN_7100690cb8`, `FUN_7100690dd8`, `FUN_7100690ef8`, `FUN_7100691018`, `FUN_71006910b0`, `FUN_71006911d0` and `FUN_7100691268` query logical IDs `0x3b`, `0x3c`, `0x3d`, `0x3e`, `0x3f`, `0x41`, `0x43` and `0x55`, respectively. Many include world/menu/status checks; several route through `FUN_7100691d4c` or reproduce its “Randomize play input” behavior.
- `FUN_7100691388` and `FUN_7100691410` query `0x5b` and `0x5c`. Unlike the other wrapper examples, both are called directly inside `FUN_71002be...`'s character locomotion update (the block around `main.c` lines 473707–473814), alongside movement-vector magnitudes and character-state checks. Their values gate locomotion timers and state flags. This makes `0x5b`/`0x5c` high-priority candidates for movement-mode input correlation, but the pseudocode does not name either action; do not label them sprint, dodge or another command without runtime correlation.
- `FUN_7100691800` reads `0x4e`; `FUN_7100691b9c` reads `0x4c`; `FUN_7100691c28` reads `0x50`. Their wrapper bodies impose different world-state gates, so the bit IDs alone do not identify the actions.
- `FUN_7100691cb4` converts IDs `0x58` and `0x59` into a signed value (-1, 0 or +1) that drives a scalar interpolation in callers. This is a paired directional/step-like value, not evidence of an attack command.
- IDs `0x71` and `0x72` are used together as gain factors by helpers such as `FUN_710068d9a8`; the helpers scale other analog values. Related helpers consume `0x73`, `0x74`, `0x76`, `0x79`–`0x84`. Treat this group as input modifiers/analog processing until proven otherwise, not as the six touch buttons.
- `FUN_7100691e2c` counts active bits `0x69`–`0x70`; `FUN_7100318900` combines that count with vector `0x14/0x15` and threshold state to produce a repeated-input count in its caller `FUN_7100318210`. This establishes a threshold/repeat path for those inputs, but does not establish that the vector is the player movement stick.

### Updated classification

The only confirmed semantic vector among the discovered pairs remains the camera's `0x12/0x13` (18/19). `0x11/0x10` and `0x14/0x15` are genuine analog-vector consumers, but their owning feature is not yet confirmed as local-character movement. The logical IDs above are genuine input-state queries, but none has yet been securely matched to the requested Switch actions (light/heavy attack, dodge/run, interact, quick item, guard, parry, lock-on or item cycling).

The logical-bit edge observer is designed for controlled runtime correlation. It records both press and release transitions for each index queried by the game. The hook is installed from `InstallGameHooks()` after the swipe-camera hook and only when the complete Switch 1.0.0 Build ID matches; it is not installed for the 1.0.3 builds. For a useful capture, use the exact Switch 1.0.0 build, turn “Randomize play input” off, remain in a safe gameplay state, and press exactly one physical Nintendo control at a time. Record the control and its observed `down`/`up` IDs before moving to the next control. Repeat the same capture for analog movement: neutral, each cardinal direction, diagonals, release, and the movement-mode control. Correlate vector candidates with character movement, not just their occurrence. No runtime capture has yet been supplied, so the IDs `0x5b` and `0x5c` remain high-priority candidates, not named actions. Until that capture exists, do not inject bits or bypass Npad for touch gameplay.


## Follow-up: existing mapping-table hooks and the next static-analysis target

A source pass over the current InstallSwipeCamera() path found that DSRM already hooks two mapping-table getters on Switch 1.0.0. These hooks were introduced for the swipe-camera behavior; they are not currently used to identify or dispatch player actions.

### Input-channel mapping getter

- Guest entry: main+0x821690 (InputMapEntry replacement).
- Each table entry has a 0x1c-byte stride.
- The replacement copies the fields at offsets +0, +4, +8, +12, +16, +20 and +24 to its output arguments. The current source interprets these as channel, paired channel, dead zone, threshold, scale, maximum and a one-byte flag.
- This is a mapping/configuration getter. It does not execute a player action.

### Logical-action mapping getter

- Guest entry: main+0x821218 (ActionMapEntry replacement).
- Each table entry also has a 0x1c-byte stride.
- The replacement copies two 32-bit values at +0 and +4, three additional 32-bit fields at +8, +12 and +24, and float scale/maximum values at +16 and +20.
- The source labels the first two outputs action and pair; the other three fields remain opaque. Do not assign semantics to them without checking the matching Ghidra pseudocode and callers.
- The decompilation notes identify a caller at main+0x82ffa8. That caller and the table's initialization/population path are therefore the next useful static-analysis targets.

Both replacements preserve the returned table data except for the existing camera-specific maximum adjustment while swipe-camera behavior is active. Neither hook currently records table entries for research, and neither is a player-action dispatcher.

### Important limitation of the current vector probe

The StickVector replacement at main+0x69a058 observes the requested index pair and the two raw mapped values, then performs the game's vector normalization. Its diagnostic does not record the guest callsite or the owning gameplay subsystem. Therefore, seeing a non-camera pair in the log proves only that some caller requested that pair while it was non-zero; it does not prove that the local player movement system owns it.

### Recommended next static pass

1. Trace the caller at main+0x82ffa8 and all callers of main+0x821218 to determine which system consumes the logical-action map.
2. Trace where the two mapping tables are populated, including the source of their entry count and the relationship between table index and logical action index.
3. Inspect the character-locomotion function around the two wrappers FUN_7100691388 / FUN_7100691410 and follow the values they gate into their state/timer branches. Keep the IDs unnamed until the table and runtime evidence agree.
4. If runtime logging is later added to the existing map-getter replacements, log each entry once during initialization (index plus raw fields), with a strict cap and no mutation beyond the current camera behavior. This can reveal the table structure, but semantic labels still require controlled physical-input correlation.

No source behavior was changed by this research note. The mapping getters are evidence for a better investigation path, not authorization to inject values or call guessed functions.


## Follow-up: deeper classification of the 0x5B / 0x5C locomotion predicates

The Library copy of the matching main.c export was searched and the relevant pseudocode ranges were read directly. This adds detail to the earlier callsite classification, but still does not provide semantic button names.

- The enclosing update routine is FUN_71002be8a0 (main+0x2be8a0; main.c around line 473279). Its body repeatedly calls the two wrappers while updating state fields and timers on param_2, using movement-related float magnitudes and character-state checks.
- FUN_7100691388 (main+0x691388) and FUN_7100691410 (main+0x691410) share the same outer gates: FUN_7100581258() must satisfy (result & 0x7ffff77f) == 0; DAT_7101b398c0 must be nonzero; and, when DAT_71022c25e8 is non-null, the float at DAT_71022c25e8 + 0xc1c must be <= 0. Only then does the wrapper query logical action 0x5B or 0x5C through FUN_710069a240.
- In FUN_71002be8a0, 0x5B is consulted repeatedly around movement-magnitude thresholds and timer/flag updates. 0x5C is checked in a nearby branch that starts a timer and sets a state flag when the movement magnitudes are small enough. This supports the conclusion that the two IDs are related locomotion-state predicates, not arbitrary menu actions.
- The code still does not reveal whether either ID means sprint, dodge, walk mode, or another movement modifier. The state machine's gates mean that an input may be physically held while the wrapper returns false because gameplay/status conditions are not satisfied.

The same export also shows FUN_71008211fc immediately before FUN_7100821218. It derives the logical-action mapping table's entry count from its begin/end pointers and a 0x1c-byte record stride. FUN_7100821218 itself only copies the seven fields of the selected record to output pointers. This further confirms that the function is a table getter, not an action dispatcher. The next static pass should trace the caller and table construction/population rather than treating the getter as a control API.

These details are static decompilation evidence only. Runtime correlation is still required before assigning semantic labels or designing a native injection route.

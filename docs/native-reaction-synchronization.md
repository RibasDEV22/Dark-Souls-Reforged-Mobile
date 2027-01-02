# Native Reaction Synchronization

**Status: correcting native saved-context pointer handling on Switch 1.0.0. Host policy/context tests and Android release build are pending in CI; in-game validation of reaction selection, unchanged HP/equilibrium, and paired-action preservation remains required.**

## 1. Goal

Synchronize a hit reaction from the PlayerMimic that actually received an attack to the corresponding owning local player. The Mimic should receive the impact, let the game's native animation/combat machinery select and execute its reaction, observe the resulting native playback, and publish evidence to its own player. The local player then validates that evidence and applies the corresponding reaction presentation.

```mermaid
sequenceDiagram
 participant A as Attack / impact path
 participant M as Victim PlayerMimic
 participant N as Native game animation
 participant O as Reaction observer
 participant T as Existing peer transport
 participant P as Owning local player
 A->>M: Impact / damage reaches Mimic
 M->>N: Native hit/reaction processing
 N-->>M: Native reaction executes
 O->>N: Observe actual track and playback
 O->>T: Publish bounded reaction evidence
 T->>P: Deliver observation
 P->>P: Validate identity, epoch, freshness and occurrence
 P->>N: Apply safe native reaction presentation
```

## 2. Core rule: observe, do not guess

The Mimic is the source of truth for **what reaction its native actor actually executed**. Damage amount, damage receipt, attacker action ID or a peer-selected clip must not be treated as proof that a particular victim reaction played.

The observer should read the native result after the impact path has had an opportunity to execute. It must distinguish a real new reaction from an already-running track, a persistent loop, a stale track, a track replacement, a blend or a native paired-action interval.

If the artificial damage path does not cause the Mimic's native machinery to select a reaction, the observer must report that no native reaction was observed. A later experiment may investigate a controlled native request path, but it must not silently fabricate evidence.

## 3. Proposed stages

### 3.1 Native impact and reaction

- Impact/damage reaches the victim Mimic through the existing combat path.
- Native game logic processes the impact and selects the reaction, if any.
- The Mimic's native animation system executes that reaction.
- Existing combat authority and damage validation remain unchanged.

### 3.2 Native Reaction Observer

Observe only verified native state. Candidate observation fields:

| Field | Purpose |
| --- | --- |
| Actor identity / generation | Scope observation to the correct Mimic instance |
| Slot / track identity | Locate the native playback source |
| Resolved animation identity | Identify the actual selected clip, if available |
| Track token / allocation identity | Detect replacement and distinguish occurrences |
| Playback time, duration and rate | Describe current phase without assuming identical clocks |
| Loop / one-shot / state flags | Separate reaction playback from continuous state |
| Native occurrence token | Deduplicate and correlate one reaction instance |
| Event sequence and timestamp | Reject out-of-order and stale observations |
| Map / session / room epoch | Reject observations crossing lifecycle boundaries |

These are candidate fields, not a finalized network schema. Only fields backed by verified native observations should be published.

### 3.3 Reaction publication

Publish a bounded occurrence record to the owning player over the existing transport path if the current protocol can safely carry it. Prefer reusing established receipt/publication infrastructure where semantics match; do not overload an unrelated receipt type merely to avoid a protocol design.

Each occurrence should have an explicit lifecycle such as `Observed → Published → Accepted → Playing → Completed/Expired`. The implementation may use a smaller state machine if the native evidence supports it.

Publication must be bounded by freshness and capacity. Duplicate samples of the same active track should update the same occurrence rather than create a new reaction every frame. A genuine same-ID restart must be distinguishable from repeated observations of one track.

### 3.4 Local-player receiver

The local player should:

1. Resolve the target actor to the currently valid local-player generation/session.
2. Validate map/session epoch, sequence, occurrence token and age.
3. Confirm that the observation describes a plausible native reaction track and supported playback state.
4. Check current native action ownership, including critical and paired-action ownership.
5. Apply the reaction through a verified native playback mechanism only when safe.
6. Track completion/expiry and prevent duplicate replay.

Receiving a clip ID must not automatically authorize a native write. Native resource validity, slot ownership, actor isolation and controller arbitration remain mandatory.

## 4. Relationship to Pair Alignment

The useful shared philosophy from `mimic_animation/pair_alignment.h` and the paired publication path is:

- observe a real native occurrence;
- capture an initial state and stable identity;
- publish bounded updates at a controlled cadence;
- let the receiver follow the occurrence with smoothing/phase awareness;
- expire the occurrence and reject stale updates.

Reaction synchronization is not identical to transform alignment. It must additionally handle native track identity, one-shot lifecycle, animation ownership, interruptions and possible engine-side prerequisites for hit reactions. Do not assume the Pair Alignment payload or smoothing policy can be copied directly.

## 5. Offline NPC-to-Mimic native reaction forwarding

The offline path now handles a native NPC hit against the registered offline PlayerMimic:

1. The existing native `HitProcess` call on the Mimic runs once with its original flags and descriptor, preserving the Mimic's ordinary gameplay damage.
2. Before the call, the hook validates actor identity and action ownership without assuming that the final impact words are already populated.
3. After source processing, the hook reads the pointer stored at `Mimic + 0x268`. `FUN_71002D8388` allocates a separate `0x1B0`-byte block aligned to `0x10`, stores its address in that actor field, and copies `0x1AA` bytes of descriptor data into the pointed block. The runtime validates and dereferences that pointer, copies the descriptor, then revalidates the Mimic binding, player table, local player, build, and offline-only session. The actor field itself is only a pointer and must never be treated as inline descriptor bytes.
4. The same native `HitProcess` entrypoint is called for the local player with the NPC attacker and copied impact context. The call uses `IncomingProcessMode(mode, false)`: bit 0 keeps it visual-only and prevents damage and native paired-action admission. The local engine builds its own node and stores its own descriptor at `local + 0x268`.
5. Before forwarding, the runtime also mirrors the native `HitReaction` gate: at least one of the descriptor's first four float inputs must be positive. The descriptor field at `0x6C` determines whether the engine runs HitReaction immediately or defers it. For the deferred case, the runtime validates the local node owner and partner handle at `local + 0x3E8`/`+0x24` without requiring an already-active paired animation state, resolves that handle back to the exact NPC through a checked mirror of the game's own group/index lookup, validates the local saved context, and calls the game's own deferred continuation `FUN_71002D96B4` (`0x2D96B4`). That routine performs the native HitEffects/HitReaction work and releases the saved context. Because it hardcodes deferred `HitReaction` argument 5 to zero, the scoped local-player forward restores bit 0 there only while that forwarded contact is active; ordinary deferred reactions keep their original arguments. `HitEffects` argument 4 is an actor-state input (`iVar2 < 1`), not the visual mode, so it is passed through unchanged. Separately, `HitReaction` calls `FUN_71002D9A68`, which has two distinct gameplay-update branches: a positive equilibrium amount can be applied, and a valid attacker can trigger a second accumulation/notification path. The runtime hooks only that internal call site. For the scoped visual-only forward it passes amount `0` and a null attacker to this helper, preventing both gameplay branches while leaving the native HitReaction descriptor and reaction-selection arguments unchanged. All non-forwarded calls retain the exact original amount and attacker. The deferred call sites are observed separately from the immediate Process path.
6. The native HitReaction machinery selects a reaction using the local player's own runtime state. No Mimic clip ID, track, slot, token, phase, or playback time is copied.

Forwarding is skipped when the hit is already visual-only, the native impact context is invalid, the source binding is stale, or a participating actor is already owned by a native critical or paired action. Pair ownership requires a native partner-handle claim between the participating actors; an unrelated node elsewhere is not enough. The deferred continuation runs only when the local node's partner handle resolves to the exact NPC that caused the contact. The nested `Apply` path inherits the visual-only scope, so it does not become an independent HP authority.

Diagnostics distinguish candidates, forwarded native calls, reaction-stage callbacks, newly observed local tracks, missing immediate tracks, pair/action guard skips, and any unexpected HP/equilibrium change. A new track is only evidence that the local engine created playback; it is never copied from the Mimic.

**Runtime validation still required:** verify on Switch 1.0.0 that an NPC hit causes the local player to choose its own expected native reaction, while HP/equilibrium remain unchanged by the forwarded visual call. Then test ordinary attacks, repeated hits, death/terminal hits, and especially every paired/backstab phase. The equilibrium safety hook must be installed before this forwarding path is admitted. Confirm that paired actions continue through their original native path with the forwarding guard active.

## 6. Offline Mimic playback experiment

The offline path is a possible sandbox for learning whether broader native animation playback can reproduce reactions. Current offline replay restrictions must be inventoried rather than removed indiscriminately. Relevant restrictions include animation-key filtering (`OfflineAttackKey`), the source timelines/layers sampled by `ReplayAnimations()`, slot and resource validation, command-age checks, one-shot/token deduplication, overlay handling, and native controller/paired-action arbitration.

An experimental playback policy may broaden which **verified and valid** native animation requests are eligible. It must retain:

- valid actor and destination component identity;
- valid animation/resource keys and native allocations;
- valid slot/layer boundaries and overlay rules;
- event age, occurrence identity and duplicate suppression;
- native controller and paired-action ownership;
- bounded command and update budgets;
- separation between visual playback and combat authority.

Removing `OfflineAttackKey` alone may not be sufficient if source capture still samples only selected timelines/layers. Conversely, sampling more layers without preserving ownership rules can cause locomotion, interaction, stop or unrelated state commands to compete with reactions. Inventory and test each gate independently.

## 7. Existing code areas to investigate

- `src/runtime/mimic_animation/animation_controller.cpp` — offline replay, native playback requests, layer arbitration and paired/native ownership.
- `src/runtime/mimic_animation/animation_timeline.*` — native track observation and timeline capture.
- `src/runtime/mimic_animation/animation_state.h` — per-actor offline/remote playback state.
- `src/runtime/mimic_animation/animation_native.*` — native hooks, resource validation and playback interfaces.
- `src/runtime/mimic_combat_runtime.h` — impact observations, PvP receipts, reaction track/slot/token evidence and publication lifecycle.
- `src/runtime/mimic_combat_authority.h` and `src/runtime/mimic_parry_policy.h` — authority gates that must remain intact.
- `src/runtime/mimic_impact.h` — impact and presentation evidence types.
- `src/runtime/player_mimic.h` — existing PvP submit/receipt interfaces and protocol-facing boundaries.
- `docs/mimic-animation-module.md` — current animation architecture and limitations.

Existing reaction-related fields or receipts are not proof that the full native reaction has been observed or can be reproduced. Trace the complete path from artificial impact through native track selection, capture, publication, receipt and local playback before deciding whether any existing field can be reused.

## 8. Authority and safety invariants

- Damage/HP/stamina and gameplay outcomes remain governed by existing combat authority.
- A visual reaction message cannot apply damage, confirm a hit, open a riposte window or establish parry success.
- Do not weaken `mimic_combat_authority` or parry policy to make visual reactions appear.
- Native paired actions and their participant alignment retain priority over independent reaction playback.
- Never trust remote raw pointers, unchecked slot IDs, arbitrary clip IDs or stale actor generations.
- Keep actor identity, session/map epoch, freshness, deduplication and resource validation at both publication and receive boundaries.
- Do not change the existing 123-word snapshot or add protocol fields until a concrete need is demonstrated and compatibility is assessed.

## 9. Investigation and test plan

1. Trace an artificial hit delivered to an offline Mimic and determine whether native reaction selection actually occurs.
2. Identify the exact native track/slot transition that proves a new reaction began; distinguish it from unrelated action changes.
3. Trace all offline replay gates and source-layer sampling before broadening the experiment.
4. Build a diagnostic-only observer first; log actor/slot/track/token/clip/time and lifecycle without issuing playback writes.
5. Compare observed reactions against controlled native gameplay cases, including ordinary hits, repeated same-clip reactions, interrupted reactions and paired critical actions.
6. In an isolated offline experiment, test safe native playback on a separate destination actor/slot while retaining all ownership and resource guards.
7. Only after local playback is reliable, prototype bounded publication and receiver validation over the existing transport.
8. Run two-device tests across latency/jitter, different frame rates, reconnects, map transitions, actor respawn and duplicate/out-of-order samples.

## 10. Initial implementation checkpoint

The first implementation slice is now present on main:

- When offline attack mirroring is disabled, TickOfflineBot() keeps the Mimic's native graph advancing through TickLocalPassive(), including while defense capture is active. This avoids treating disabled mirroring as permission to stop native graph updates.
- The authorized offline player-victim Process path now opens a scoped, read-only native presentation observer. Existing verified hooks record whether Effects, Impulse and Reaction stages ran; a newly observed critical track is captured when the current observer can identify one.
- A per-contact diagnostic log reports the native stage mask and any captured reaction clip/slot/token.
- A read-only snapshot now samples all 29 native animation slots before and after the hit pipeline. It reports newly started/replaced tracks and same-clip restarts when the native token or playback clock demonstrates a new occurrence.
- Static policy assertions cover which authority types may enter native presentation observation.
- The animation policy suite now exercises valid tracks, replacements, same-clip restarts, state-start transitions, loop changes and invalid slot/token rejection.

The initial diagnostic slice and the all-29-slot snapshot passed an ARM64 release build through GitLab, including native C++ compilation and APK signature/alignment checks. The resulting APK was approximately 24 MB. GitHub Actions run #916 passed the extended host regression suite, including the Mimic animation policy tests and isolated Mimic combat authority tests. This work does not force a clip, widen the attack whitelist, change HP/damage authority, or modify the network protocol. A Reaction stage call is evidence that the native reaction routine ran; a new resolved track is stronger evidence of playback, but device testing is still required to confirm visible pose progression.

## 11. Open questions

- Does artificial damage currently invoke the same native reaction-selection path as a normal hit?
- Which verified native hook/track boundary exposes the selected victim reaction?
- Does the Mimic's reaction depend on transient hit context, attacker/weapon state, damage class, poise/stability, or native paired-action state that cannot be reproduced by clip ID alone?
- Can the local player's native actor safely accept the observed reaction, or must it be triggered through a higher-level native event?
- What is the correct source of playback phase when the source and destination native tracks have different start times or durations?
- How should interrupted, blended, late-starting and zero-damage reactions be represented?

## 12. Scope and status

This is a design record, not an implementation specification with all native offsets or a finalized wire protocol. It does not claim complete animation coverage, successful reaction playback, two-device validation or production readiness. The immediate objective is to prove the native observation and local playback boundaries offline before introducing network synchronization.

Related: `docs/mimic-animation-module.md`, `src/runtime/mimic_animation/pair_alignment.h`, `src/runtime/mimic_combat_runtime.h`.

# RNM — incremental native remote gameplay migration

## Scope
DSRM Legacy remains the authority for rooms, matchmaking, admission, identities, session lifecycle, capture, serialization, compression, sending, receiving, validation, scheduling and application of data. The original game engine is responsible for the execution and representation of remote gameplay. Reuse existing native gameplay operations rather than rebuilding the game's networking middleware or official services.

This branch restores the complete Legacy code from 445fb4f4e36f25eb4d3d263931633a2552f448e7 as a regression baseline. Legacy remote gameplay remains active until a validated native replacement is available. This is not yet RNM gameplay. The earlier removal commit remains in history.

## Migration
1. Confirm baseline compilation and preserve all launcher/network features.
2. Extract a remote gameplay backend boundary from the existing runtime, leaving capture, peer generations, transport and admission unchanged.
3. Investigate native entity creation, identity/profile prerequisites, controller initialization and teardown. Investigate original session/middleware only where required by those operations. No official service connections.
4. Add an opt-in experimental native player backend for the exact Switch 1.0.0 NSO; validate build ID, ABI, allocation, thread ownership, references and lifetime. Never enable both backends for one participant.
5. Test spawn/despawn and same-map motion on two devices, then equipment, appearance, animation and other states. Keep persistent saves untouched during tests.
6. Replace legacy gameplay subsystems individually only after regression checks. World events and cross-map behavior are later stages.

## Safety and acceptance
Use runtime-only changes; no permanent executable edits. Keep bounded queues, strict validation, generation checks, nonblocking network workers and controlled cleanup. Do not treat room admission or transport connection as native entity readiness. Keep the legacy backend available as a test baseline, not a concurrent authority. No production release or merge into main before device validation.

The native gameplay backend is not implemented or device-validated by this restoration.

## Native spatial trial (first implementation)
- Existing Legacy factory already selects controller type 2. Reuse it, existing profile/graphics registration, ownership, session and input paths.
- Adapt validated snapshots to the original basic spatial record at the verified receiver call site only. Runtime scans the known controller update range for exactly one matching BL and checks the loaded build; no assumed instruction address. Scope injection to the original frame call and registered remote actor/controller/spatial object.
- A snapshot is consumed once per peer generation. Legacy motion remains the fallback until native reception is observed; lack of recent consumption or sustained divergence returns to Legacy. Native and Legacy motion do not write in the same post-frame update when native ownership is active.
- Appearance, animations, effects, combat, death, world, and identity remain Legacy for this stage. The unknown caller body and identity gating mean the hook may be unavailable or never invoked; device logs and two-player validation are required before extending the trial.
- No changes to the communication protocol or official network services.

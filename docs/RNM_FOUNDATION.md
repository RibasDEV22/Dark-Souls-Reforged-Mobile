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

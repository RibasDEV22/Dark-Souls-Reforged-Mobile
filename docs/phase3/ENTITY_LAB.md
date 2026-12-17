# Entity Lab — first native offline experiment

## Scope
Developer-only diagnostic for creating new native NPCs, not repurposing existing enemies.
Target: exact Switch 1.0.0 NSO build ID `5a797a3a5da6c4f3468cb7c84e4dde6300000000000000000000000000000000`.
The existing PlayerMimic build guard and frame hook are reused. Hooks are checked at their original BL targets before installation. No public API, custom AI, despawn manager, reward/loot/damage changes, or multiplayer entity replication are included.

## How to test
1. Back up the save or create a disposable character. Start the supported game offline.
2. Developer menu → Entity Lab → Prepare catalog / reserve slots. Return to the game.
3. Wait in the world while the catalog scans the native map list. Newly loaded offline regions reserve four hidden slots while developer access is active, even before pressing Prepare. If the current region was already loaded without a reservation, fully unload/reload that region; a bonfire reset or a neighboring block may reuse the existing group. No NPCs are created yet.
4. Reopen the Lab, search for the original localized name, model, NPC parameter, Think parameter or map. Select an actual variant and faction; choose a nearby distance (1–10 m).
5. Press Spawn Entity and return to the game. Reopen the Lab to read/copy the result. A queued request is not a spawn confirmation.
6. Start with a common local enemy. Repeat the same variant and verify distinct slots, IDs and no change to existing actors. Then test a model from another map, variations, human NPCs and bosses. Copy the result: it preserves the selected variant, last spawn outcome and latest reservation/caches diagnostic even during catalog indexing. Report that text and logs tagged EntityLab. Reload the map before joining multiplayer.

Catalog indexes type-2 NPC parts across the game-provided map list, not only the current map. Different NpcParam/ThinkParam/Human/model-type combinations retain their own entries. Search is global; the selector displays up to 500 matching rows at once. Failed map loads are reported; prepare again to retry them. Catalog completeness depends on native MapStudio resources; no hardcoded shortlist, and no guarantee that scripted bosses/conditional variants or DLC dependencies have been captured or can instantiate successfully. The four-slot cap is intentional for the initial native allocation trial. Names use the exact NpcParam row's nameId (+0x08) and native localized FMG lookup (0x5E98A8); the catalog resolves names incrementally on the guest frame. If no localized entry exists, the Android worker reads the exact local NpcParam row label (marked PARAM) from the installed game's own resources. Missing labels remain explicitly unknown; no guessed enemy name or asset is bundled.

## Native path (offsets relative to main)
- MSB catalog loads: 0x1B4154 / release 0x1B3394, state +0x38, parsed data +0x50. Category-2 view +0x1E8/+0x1F0.
- Native group allocation 0x2EBFFC and auxiliary caches 0x2FAADC. Reserve capacity before loading; restore logical counts until a spawn is requested. Group cleanup uses the original destructor 0x2EBF5C and the incremental unload call to 0x2EC664 in 0x31CADC; supplemental descriptors are retained until native actor destruction completes.
- Add new descriptors to copies of global PARTS/MODEL tables at their ends; preserve all original indices and category entries. Hook category-base lookup only in the factory for supplemental slots; reverse lookup validates their actor identity.
- Create one slot with 0x2EC0E0 → 0x2E990C → EnemyIns/PlayerIns. Initialize with 0x2E9CC0, then individual virtual finalizers +0x88/+0x6A0. Validate lookup via 0x323B58 plus the controller’s real EntityID lookup (0x31CD00), not the unrelated actor field +0x280. Append a unique EntityID/key to the controller script table.
- Copy source NpcParam and ThinkParam identifiers, strip foreign collision/talk/move-point bindings, match local draw groups and derive position from player pose. Use native resources and actor lifecycle.
- Faction presets: native default, 1 friendly, 13 hostile, 0 neutral, 6 ordinary enemy. Apply only to the new actor and refresh the native relation component (0x2C3E84); protected team 5 is not changed. Actual behavior is to be checked in-game.
- Confirmation requires matching new slot, key, map/part index, resource readiness, transform, HP and native EntityID. A timeout is not success. No forced removal if initialization fails; use normal map reload.
- Model loading uses the actor's native loading workflow. Cross-map ThinkParam scripts, boss events and special dependencies have not been verified on device. The independent map scan does not implement a new AI manager.

## Verification status
Host C++ policy tests cover variant identity, capacity, global-to-local index translation, script-table bounds, faction and distance checks, and JNI-safe UTF-16 name encoding. Android APK/device and actual runtime behavior must still be validated. Do not assume a successful build proves that all enemy types can spawn or that AI or save isolation is correct. Run offline using a disposable save.
Future synchronization should identify only confirmed Lab-created actors and use stable logical IDs instead of pointers; it is outside this change.

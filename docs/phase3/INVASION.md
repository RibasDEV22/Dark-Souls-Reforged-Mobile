# Invasion Mimic — combat and local visual

The existing roster-role JNI trailer and P2P snapshot formats are unchanged.
The invasion policy is isolated in mimic_invasion.h; the local body visual is
isolated in mimic_invasion_runtime.h. Combat uses validated native actor bindings.

- Invader replicas and the local online invader cannot damage NPCs through the
  existing native hit process/apply hooks.
- Opposing player roles can use the native hit pipeline when one participant is
  local and the other is a validated registered replica. No forced HP subtraction,
  global protection overrides or PvP NPC receipts. The victim publishes its own HP.
- Replica-to-replica PvP is blocked; invader teammates cannot damage one another.
- The local online invader uses a separate, session-scoped render-only overlay.
  The actual actor body and personal profile remain unchanged; body 2 remains
  reserved for remote replicas. Legacy residual recovery is independent.
- The offline test still spawns an invader replica; the local player is its opponent.

## Device validation
Offline: Runtime > Modo: invasor (experimental) > Testar spawn do Mimic.
Verify NPC HP does not fall and local HP does fall when the replica hits.
Online: use an invasion-enabled room and reach the same map. Test both directions,
NPC damage rejection, ally NPC damage, two invaders, death and leave/rejoin.
Check Invasion combat counters and local visual status. Use a backup save.
Native collision/target selection, TeamType/AI allegiance, shader appearance,
HP reduction through actual PvP hits and body restoration on device are not yet
validated. Body 2 is a native candidate, not a proven shader or faction setter.
The animation module, warp and signaling protocol are untouched.

## Bonfire lock
A confirmed room roster with any invader (including the local invader) locks rest
until the last invader is removed. Roster updates use a separate local JNI flag,
not peer state freshness or P2P connectivity. The roster is published before
resuming menu simulation or notifying room-entry UI. On unlock, the reset
counter is sampled before clearing the native lock so an already observed
invasion-period reset is not broadcast as a new rest. Disconnect grace retains the lock;
explicit leave, room closure and shutdown clear it. Offline invasion diagnostics
also lock rest while the registered invader Mimic exists.

The exact Switch 1.0.0 NSO (build ID 5A797A3A...) was checked against the
original text: dispatcher case 0x36 calls body getter 2D32C0 at 1861B8
(instruction 94053442), then checks allowed types 0, 1, 8 before recovery
306AFC and reset 323130. A site-only hook returns the rejected type 2 while
locked; it does not mutate the actual character type or affect other callers.
The Java world-reset bridge cancels pending broadcasts/requests and rejects
invasion rest messages; the native queue is also guarded. Already-running
native reset cycles are allowed to finish rather than forcibly interrupted.

Device checks: try resting as host, ally and invader, across maps, during a
brief P2P reconnect, with two invaders and after both leave. Check Fogueira
diagnostic (hook ON, denied attempts, denied remote resets). The gate prevents
the identified recovery/reset branch; visual prompt, menu, sit animation and
other native interaction paths are not yet verified or patched. No changes
to animation, damage, warp, save or P2P wire formats.

## Guest return and PvP follow-up
Ally admission checkpoint no longer requires temporary-save routing when the configured session uses personal saves. It only adopts a valid host checkpoint in the host map, with a validated living local actor and a captured personal checkpoint. Invaders never adopt it. In personal-save mode this may be autosaved; manual living return still restores the captured checkpoint. Defeated invaders latch the native zero-HP actor independently of lobby membership and wait for observed native world/actor transition and living respawn before any return warp. This avoids the prior immediate HP-zero finish; exact loading-screen timing and cases with no transition need device validation. Direct authenticated opponent receipt routing is preferred where available, with host relay fallback. Receipt role/map/identity/dedup gates are unchanged. This does not prove native target eligibility for locally controlled invaders; native combat counters still need comparison in both directions.

Native Process 02d6b88 (Ghidra 488214–488243) uses mode bit 0 to gate native paired admission. The incoming visual-only flag intentionally remains set because simply clearing it can cause independently applied native damage in addition to the authoritative receipt. Incoming authorized contact is also captured in Process, not just Apply, and outgoing invader diagnostic counters distinguish contact, authorization, native HP change and receipt. These diagnose missing native collision/faction contacts versus transport loss without bypassing protection checks. Direct/relayed reordering is handled by a bounded per-attacker receipt window.

## Local invader render lease (Switch 1.0.0)
Ghidra C 513217–513236 constructs actor+0x40 (ChrModel, vtable 1b29928)
and actor+0x7e8 (equipment model, vtable 1b29860); constructors at
953569 and 948686 establish their identities. Native visual setters at
953923–953990 and 950777–950805 update the ghost byte, palette selector
and render dirty bits 0x08/0x10. 1087816–1087915 shows body-2 ordinary
invader palette 3 (alternate 8); 959549–959620 sends these model fields
to graphics commands. The new frame-thread lease uses only those render
fields, preserving the ghost byte's high bit and unrelated dirty bits.
It never writes the local body (+0xac), personal profile (+0xa4), faction,
equipment, opacity, animation, save files or wire snapshot. Request requires
network active, not hosting, both admission and roster Invader, stage 2.
Both model identities are verified against current slot zero, exact build,
personal profile, native vtable, render ID and other registered actors'
model pointers. Apply on verified stable frames; restore the native values
only if still owned, adopt independently changed native values as baseline,
and rebind if a model is reconstructed. Never dereference a cached model
after its identity is lost. Force-close leaves no persisted overlay or
cleanup requirement; a fresh process starts with an empty lease and offline
role. Existing legacy recovery still only repairs body 1/2 when personal
profile independently has normal body 0/8; no guessing or save edit if both
are already phantom. Visual result, especially equipped weapon coverage,
render command timing and alternate palette, requires actual device testing.
Test invasion, leave, death, reconnect, map change, equipment swap,
force-stop during invasion, restart and switch character with a backup save.

### Follow-up: native graphics handle and body intensity
Device report: local invader was unchanged. The previous signed model ID check was incorrect. Ghidra C 1443543–1443580 (0897144) constructs live entity handles with bit 31 set, and 1119512–1119670, 958486–958520 and 969417–969482 show the model constructors storing that handle at +8. Thus signed >=0 rejected actual live models, including the offline palette tester. Use unsigned tagged handle validation (reject null, untagged and all-ones sentinel) with existing live actor/profile/vtable and alias checks. Native 05942dc sets body strength at +0x88 to 1.0; 05a6d34 (C 969588–969597) submits it with the palette command. Save and restore that value independently using the same ownership policy; equipment has a palette-only command (059c118). Run lease before the native frame and reconcile after session changes, without setting body/profile values or modifying saves. Added policy assertions for tagged handles and strength restoration, and clearer identity/eligibility diagnostic states. Visual output still requires device testing.

## Native attack-faction admission
Switch 1.0.0 Ghidra C lines 424936 and 540567 show two hit-dispatch
paths calling 02d5eec before entering the hit pipeline. Lines
487441–487504 show collision/state checks and a separate faction
predicate (0378884). Lines 607956–607970 show that predicate indexing
a 19-by-19 attack relationship matrix using 02d46f4, which reads
actor+0xb0 (with an effect-specific override). The body getter at
02d32c0 reads actor+0xac instead. Thus a render-only invader does not
necessarily become an opponent in this early native attack gate.
The patch hooks only the unique pristine direct BL to 0378884 in
02d5eec..02d601f. It uses the existing validated local/replica combat
binding and session roles to permit opposing PvP contacts, reject
blocked ones, and retain the native result for unrelated contacts.
No global TeamType table, personal body/profile, NPC protections,
collision preconditions, transport, HP setter or save writes change.
Diagnostic: PvP facção (hook 1/1, authorized, native rejections
corrected, blocked). On both devices compare that line with invader
contact/authorization/HP/receipt and PvP network counters. Test normal
attacks and guarded/dodged hits in both directions, a host plus ally,
NPCs and two invaders. Runtime hook installation and actual gameplay
remain subject to device verification.

## Native faction lifecycle — RNM invasion asymmetry
Switch 1.0.0: actor+0xb0 is the base TeamType; 02d46f4 returns the effective team (including the native special-effect override). 02d4734 (player vtable +0x140) recalculates it from body and native classification. 0323dfc also computes it with 02d48e4 and writes the multiplayer classification byte. The earlier appearance-only local invader is still a normal team when the engine recalculates it. 03787c4 consults the 19x19 hostility matrix at 1b05551; 0378884 consults the attack matrix at 1b053e8. Both matrices' 1/2/4 vs 3 cells were recovered from the supplied Ghidra database and checked in both directions. Same-side cells among these four teams are zero. The frame-owned lease verifies those cells in the loaded image before any change. The native selection filters and damage pipeline remain in charge.

The local admitted, living invader uses team 3 only while a registered, fresh, living host/ally is present on the same map. Registered online invader replicas use ordinary team 3; host/ally replicas retain normal teams 1/2/4 or correct a phantom player class to the normal team matching their existing body. Unknown, protected and special base teams are not overwritten; the native effective getter and special effects are unchanged. Offline bots, NPCs, profile, body, rendering, save, world, and network data are untouched. No synthetic lock-on or collision/damage bypass is added. The existing scoped combat admission hook remains as before.

Reconcile before the native frame and after spawn/appearance/return processing. A lease adopts an independently changed normal baseline and only restores a value still owned, on the same verified manager/slot/actor/profile/key. Suspend on reconstruction, return, invalid admission, defeat or stale peers; do not dereference cached actors if the table is unreadable. Matrix checks are once per exact image; bounded peer checks use try-lock and do not block the frame.

Device acceptance: both players should see native matrices OK in the developer Invasion line. Invading device base TeamType should be 3 with a living host/ally replica, host base normally 1/4. Verify lock-on and normal attacks both ways, ally targets, two invaders, no same-side damage, native guard/roll and paired reactions, equipment refresh, native effects/NPC hostility, map changes, return/death and singleplayer after leaving. Compare existing native contact/authorization/HP/receipt and network counters. The camera-specific selection call chain and actual device behavior are not yet proven; do not claim this is device-validated merely from static assertions or a build.


## NPC damage against an online invader
The native combat bridge originally discarded an unregistered attacker before checking the victim's role. Native NPCs therefore bypassed invasion policy, including the early attack predicate, which previously accepted player-player contacts only. Resolve the verified NPC class against the live player table first, reject NPC contacts against an admitted slot-zero invader or a registered same-receipt-epoch online invader replica, and repeat the check in the existing Process/Apply authority gates. Exact Switch 1.0.0 NPC constructor and attack-matrix call sites were cross-checked against the supplied decompilation. No global faction matrix, HP setter, profile, save or transport changes. Online host/ally, offline bots, PvP and non-NPC/environmental damage keep their previous policy. The local check is independent of opponent snapshot freshness; admission, return and defeat still govern it. Developer diagnostics: Invasion NPC local/replica blocked contacts. Device acceptance: invasion with nearby enemies, both peers, enemy attacks toward host/ally, PvP hits both ways, fall damage, leave and offline play. AI target selection is not altered; special scripted damage outside the existing hooks is not covered.

# Entity Foundation I — HP / alive-dead shadow synchronization
Host publishes bounded NPC health snapshots once per second via the existing
authenticated room gameplay channel; allies compare their own exact-build
native catalog. No server changes, extra hooks, save writes, AI changes,
forced death, damage, respawn or NPC HP writes. The existing admin multiplayer
report includes matched, missing, divergent HP, divergent life state, identity
conflicts and rejected observations. This does not yet synchronize gameplay HP.

Static evidence: WORLD_RESEARCH.md documents the native WorldChrManager group
resolver (+0x430, 29 groups, group count +0, table +8, 0x38 stride), native key
at actor+0xB4 and secondary ID at +0x500. Existing combat code identifies NPC
vtable 0x1B02148 and observes current/max HP at +0x388/+0x38C. Native acquisition
is frame-thread only, exact Switch 1.0.0, at 2 Hz, guarded against warp/reset,
bounded to 4096 slots/128 candidates; no pointers transmitted. The map is the
local player's loaded map context, not verified per-actor map membership.
Group key and secondary ID are candidate identities, not proven stable MSB
IDs. Matching max HP is an additional conservative consistency check, not
proof of identity. Zero HP is observed, not inferred from missing actors.
Unknown or invalid rows are excluded. Oversized catalogs fail closed.
The protocol uses room/link/host checks, increasing sequence and 2.5 s freshness.

Device test: use two copies of disposable saves on the exact supported build,
same Burg map, ally entry, compare catalog and hit one enemy on host. The
admin report must show the specific HP divergence, then zero-HP divergence
if host kills it while the local enemy remains alive. Repeat after rest, map
reload and reconnect; compare actual NPC identities, not merely counts.
Before enabling native HP application, establish stable per-actor map/MSB
identity across both devices and resets, verify temporary-save isolation and
native death/reward consequences, then test a bounded nonfatal setter path.

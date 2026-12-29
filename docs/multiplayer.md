# Multiplayer architecture and development

Reforged develops independent multiplayer services, not official Dark Souls matchmaking. The goal is to reuse game-native character behavior wherever possible while providing custom session management, transport and synchronization.

## Network topology

### From regional relays to Nexus

Earlier development used five regional servers in Frankfurt, Virginia, Ohio, Oregon and Singapore. This historical topology is no longer the required deployment architecture.

The current Nexus single-master design consolidates discovery, room membership, presence and connection signaling into one project-operated server. The legacy gameplay relay cluster is disabled in this mode. WebRTC remains the active transport foundation: the host negotiates a data channel with each guest, and gameplay traffic can travel directly between devices. STUN assists connectivity discovery; optional external TURN can relay encrypted traffic when direct connectivity is unavailable. Consequently, one project-operated server does not mean that every network can connect without external relay services.

The architecture reduces operational dependencies and avoids routing all gameplay traffic through the former regional cluster. It does not establish an 80% bandwidth saving, guaranteed lower latency or unlimited capacity. Rooms are hosted by players; the directory holds ephemeral session state, and a server restart can clear that state. The configured production region is Virginia; actual service availability depends on deployment and compatible client releases.

### Directory efficiency and connection recovery

The server protocol supports optional directory subscriptions, suppression of identical snapshots and revisioned directory updates. Compatible clients can stop receiving directory updates when unnecessary and resume with a fresh snapshot. Delta updates can reduce repeated room metadata transfers; full snapshots remain available for recovery and legacy clients. Session membership and presence are separate from directory subscriptions.

Connection recovery uses temporary session identity and renewed peer negotiation. Room admission and a connected gameplay channel are separate milestones. A successful lobby connection alone does not establish synchronized gameplay.

Experimental ZeroTier integration is not the documented production transport. The server contains conditional identity and room diagnostics and an experimental gameplay trial path; these are not enabled by the documented production deployment. Their existence does not establish end-to-end overlay compatibility or device validation.

A conceptual view of the current architecture:

```mermaid
flowchart TD
    A[Host] <-->|Signaling| S[Nexus single master]
    B[Guest] <-->|Signaling| S
    A <-->|WebRTC direct when possible| B
    A -.-> T[Optional external TURN]
    T -.-> B
```

The master is not a dedicated simulation of the entire game world.

LAN mode supports reachable local IP networks, including Wi-Fi and hotspots, and direct local IP connections. Internet access is not required for local play. Bluetooth pairing alone does not establish a compatible IP connection.

Connection recovery, bounded network work, compact serialization and snapshot handling are development priorities. Participants should use matching compatible builds. Version mismatches can prevent sessions from opening.

## Nexus service capabilities

The server implementation separates the control plane (room discovery, membership, presence and signaling) from peer gameplay and communication channels.

| Capability | Server implementation and limitations |
| --- | --- |
| Global presence | Counts connected player identities, distinguishing normal participants and invaders; disconnected identities in reconnect grace are excluded. |
| Room directory | Optional subscriptions and revisioned deltas; full snapshots recover missing baselines. |
| Reconnection | A temporary resume token restores eligible in-memory sessions within the configured grace period (45 seconds by default). Peer links are renegotiated with fresh generations. |
| Connectivity | STUN and optional external TURN, including Cloudflare TURN integration. Direct connectivity is not guaranteed on restrictive networks. |
| Network diagnostics | Host-reported peer latency and route information; advisory rather than independently verified measurements. |
| Build compatibility | Room admission checks matching build identifiers and rejects the same installation as the host. |
| Service health | A health endpoint reports process availability, not successful peer connectivity or gameplay synchronization. |

The documented deployment uses a single instance. Restarting or redeploying can clear rooms and session identities. The service is not a persistent player-account or world-state database.

## Session lifecycle and world state

The host supplies the session context. Joining involves establishing connectivity, selecting a role and aligning the guest with the host's world and checkpoint. Leaving, disconnecting or changing characters requires cleanup so stale session state does not affect subsequent sessions.

World synchronization has separate development paths for enemy health, ground items, world events, registry state, resets and combat receipts. Their presence in the client does not mean that every category is complete or active in every build. In particular, the current WorldSync bootstrap handshake is read-only: it does not apply remote world writes and does not declare gameplay ready. The server is not an authoritative world simulator. Persistent progression, save isolation, interrupted-session recovery and reconciliation remain experimental; do not assume that enemy, boss, item or progression state transfers permanently. Back up saves before beta testing.

## PlayerMimic

PlayerMimic represents remote participants using game-native character capabilities. Unlike a purely visual remote avatar, it aims to reproduce movement, equipment, appearance, actions and relevant gameplay interactions. Custom synchronization bridges gaps in native behavior.

Movement interpolation must balance smoothness against responsiveness. Short actions, transitions and paired animations require special handling so that delayed or duplicated network events do not replay obsolete actions. Offline mimic tools provide a controlled development environment, including optional guard and parry replay; they are not necessarily public gameplay features.

## Cooperative play and invasions

The server implements password-protected ally admission and passwordless invasion admission, subject to eligibility and capacity. Manual global rooms allow invasions, with up to two invaders within the overall room limit. The spontaneous invasion extension advertises eligible active worlds and can establish a temporary two-player session; build compatibility, cooldown and self-targeting checks apply. These are server-side admission capabilities, not proof that combat or world synchronization is complete in a released APK.

Cooperative players aim to explore and interact with enemies together. Invasions introduce opposing roles and separate session outcomes. Bonfire restrictions during invasions and return-to-world handling are design elements. Enemy interaction, damage eligibility and progression consistency remain active development areas.

PvP development distinguishes confirmed gameplay outcomes from visual presentation. Native damage is preferred when reliable; scoped recovery is being developed for cases where expected local damage or impact feedback is missing. The goal is to avoid duplicate damage while restoring appropriate reactions and visual feedback. Paired actions such as parries and backstabs require coordinated presentation on both participants. Recent development addresses stale events, duplicate reactions and paired stability. These changes are not a guarantee of fully stable PvP.

## Visual effects synchronization

Character appearance and persistent effects are separate synchronization concerns. A modular effect system is intended to reproduce relevant action-related visuals, temporary effects and persistent status presentation without duplicating effects already produced locally. Healing visuals, equipment effects and action feedback are examples of coverage goals. Exact effect coverage remains under development.

## Communication and interface

Text chat and optional voice communication are integrated into the multiplayer interface. Compatible clients negotiate separate peer communication links for text and opt-in voice. Communication groups can distinguish world, cooperative and invader channels. The lobby manages preferences and signaling rather than carrying chat messages or audio itself. Microphone permission is required for voice. Independent volume controls and communication settings help players balance game audio and speech. Multiplayer should not pause the shared world merely because one participant opens a local menu.

## Project announcements

The Nexus server also implements a central announcement service, independent of gameplay rooms. Compatible clients can retrieve published update, maintenance, information and important notices, including available translations. Conditional requests and long polling reduce repeated retrieval of unchanged notices. Translation assistance is optional and administrator-controlled.

Acknowledgment totals are conservative estimates, not exact player counts or proof of reading. Shared networks can cause undercounting. Announcement storage is in memory by default, with optional persistence; the documented free deployment does not guarantee durable history across restarts.

## Nexus and persistent private worlds

Private runtime integration is an active development direction distinct from the existing Nexus single-master signaling architecture. The longer-term concept is persistent private sessions with server-managed world state, progression, active and inactive areas and configurable world lifecycle rules. This differs from a relay-only service. Recent integration work does not establish that complete 24/7 dedicated worlds are publicly available. Persistence, recovery and authoritative world behavior require further validation.

## Compatibility and known limitations

Multiplayer primarily targets the Nintendo Switch 1.0.0 executable. Use identical compatible launcher builds. Global availability depends on service status and release readiness. Network quality, device performance and game-state differences can affect results. Report reproducible problems without publishing credentials, private network details or game data.

[Return to documentation index](../README.md)

## PlayerMimic technical overview

For a dedicated explanation of native character representation, movement, animation synchronization, combat presentation and development status, see [PlayerMimic](player-mimic.md).

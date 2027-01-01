# PlayerMimic — native remote character representation

PlayerMimic is Reforged Mobile's game-integrated character representation technology for its independent multiplayer system. It is not a pre-rendered avatar, a generic external 3D model, or a replacement game engine. It uses the original game's character resources and native actor systems where supported, with Reforged-specific synchronization and presentation logic.

The primary integration target is Switch 1.0.0. General loader compatibility with 1.0.3 does not establish PlayerMimic compatibility with that update.

## Origins and development

On November 30, 2026, the developer demonstrated an offline full-body native character replica on a Galaxy A56, including rendered equipment and observed enemy targeting. This established a development milestone, not complete online gameplay. Subsequent work expanded the prototype into a network-aware representation system with movement, appearance, animation and combat integration.

## Architecture

```mermaid
flowchart LR
 A[Local native character] --> B[State observation]
 B --> C[Peer transport]
 C --> D[Validated remote state]
 D --> E[PlayerMimic actor]
 E --> F[Native animation and rendering]
 D --> G[Combat and world integration]
```

The network transports character observations rather than process pointers or complete memory copies. Each participant's runtime owns its local representation. The signaling service helps peers discover and establish sessions; it does not render characters or simulate the entire game world.

## Character appearance and lifecycle

Native actor construction and appearance integration allow a replica to use original body, face and equipment resources. Equipment and appearance updates are handled independently from movement. Actor ownership, map transitions, respawn and disconnection require lifecycle management so that stale observations cannot indefinitely control a previous character.

Native character representation does not imply unlimited actor capacity, perfect equipment coverage or complete native online behavior.

## Movement and presentation

Reforged develops native movement integration alongside an interpolated fallback. Continuous movement can be smoothed using a bounded history of accepted observations. Adaptive presentation buffering responds to network jitter; discontinuities and world transitions require resetting history rather than interpolating across unrelated positions.

Development uses a 24 Hz online pose observation cadence and up to 45 Hz local animation observation. These are implementation targets, not guarantees of network latency or displayed frame rate. Short actions require different timing treatment from continuous locomotion.

## Native animation synchronization

The animation system observes native animation requests, active tracks and playback progression. It distinguishes continuous loops such as idle and locomotion from one-shot actions such as attacks and rolls. Independent upper- and lower-body actions must coexist without unnecessarily restarting healthy tracks.

Native-first playback and controlled fallback aim to preserve the original animation graph. The system tracks action identity and completion, rejects obsolete observations and attempts to recover valid locomotion after an action ends. Unknown or uncatalogued animations remain a coverage limitation. Partial poses, residual action poses and stalled animation playback are known development issues; a complete animation catalogue is not claimed.

Offline defensive replay also exists as a development tool for observing guard and parry animations. Visual replay does not establish successful defensive gameplay or damage handling.

## Combat and paired actions

Combat presentation and gameplay authority are separate. An animation appearing on a replica is not proof that damage, stamina, hit reactions or enemy state changed correctly. Reforged investigates native combat integration and independent synchronization mechanisms for outcomes that cannot be reproduced reliably through native paths alone.

Backstabs and parries require coordinated attacker and recipient behavior. Independent visual playback and native paired-action integration are development paths; correct alignment, reciprocal gameplay state, damage consistency and transition recovery still require validation. Visual-only fallback must not be described as a completed native paired interaction.

### Proposed Native Reaction Synchronization

A proposed experimental path would let the victim PlayerMimic receive an impact, execute the reaction selected by the native game engine, observe that actual reaction, and publish its animation/track and playback evidence to its owning local player. The local player would validate the actor and reaction occurrence before applying the corresponding native presentation. This is a design proposal only; implementation, protocol and two-device validation are not yet claimed.

See [Native Reaction Synchronization](native-reaction-synchronization.md) for the proposed flow, candidate observation data, authority boundaries and validation plan.

## Effects and world interaction

Equipment appearance, selected character effects, phantom presentation and gameplay observations have separate synchronization responsibilities. Full effect coverage, world event synchronization, enemy behavior and save progression are not implied by a working remote actor.

The project aims to preserve original game behavior wherever feasible, adding Android-oriented multiplayer integration rather than recreating the game. Host and peer roles, world admission and gameplay synchronization are described in the multiplayer guide.

## Development status

| Area | Status |
| --- | --- |
| Native full-body representation | Demonstrated offline; online integration in development |
| Appearance and equipment | Implemented development paths |
| Native movement and interpolated fallback | Development implementations |
| Layered animation synchronization | Implemented development paths; coverage and continuity issues remain |
| Defensive offline replay | Experimental |
| Combat outcomes and paired interactions | Active development and validation |
| Phantom and character effects | Partial coverage |
| Complete world synchronization | Not established |
| Switch 1.0.3 integration | Not established |

No universal compatibility, animation coverage or multiplayer stability guarantee is made. Public release availability is separate from development status.

[Multiplayer and Nexus](multiplayer.md) · [Runtime architecture](runtime-architecture.md) · [Official website](https://ribasdev22.github.io/Dark-Souls-Reforged-Mobile/) · [Documentation index](../README.md)

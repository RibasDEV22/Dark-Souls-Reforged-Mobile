# Multiplayer architecture

Dark Souls: Reforged Mobile (DSRM) develops an independent multiplayer layer for Android, separate from the official Nintendo and FromSoftware services. It combines game-native character behavior with custom session management and network synchronization.

## Global and local play

Global mode uses a room directory and regional relays to connect players across networks. Route selection considers latency, jitter and connection reliability. Direct peer communication is preferred where supported, with relay routing available when direct connectivity is unsuitable. A relay transports session information; it does not run a complete copy of the game.

LAN mode discovers rooms on reachable local IP networks, including Wi-Fi and hotspots. Direct local IP connection is also supported. Internet access is not required for LAN play; Bluetooth pairing alone does not establish an IP network.

## Sessions and world synchronization

The host provides the session context. Guests join as allies or opposing invaders, subject to the rules of the installed build. The project synchronizes player representations, movement, appearance, equipment, selected animations and gameplay events. Checkpoint alignment and return-to-world behavior are designed to keep session transitions coherent.

The PlayerMimic technology represents other players using game-native character capabilities rather than merely drawing a remote avatar. Native behavior is reused where possible; custom synchronization bridges the gaps. Coverage of animations, effects and world events is still evolving.

## Cooperative play and PvP

Cooperative sessions aim to let players explore and fight enemies together. Invasions introduce opposing player roles and dedicated session outcomes. Bonfire restrictions during invasions and return-to-world handling are part of the design. PvP hit handling, damage reconciliation, impact reactions and paired animations remain active development areas; they are not guaranteed to work in every situation.

## Communication

Text chat and opt-in voice communication are integrated into the multiplayer interface. Voice requires microphone permission. World, cooperative and invasion communication options may vary by build. Voice and game volume can be adjusted independently.

## Compatibility and status

Multiplayer targets the Nintendo Switch 1.0.0 game executable. All participants should use the same compatible Reforged launcher build. Global availability depends on service status and the public release. LAN availability also depends on local network reachability. Back up personal saves before experimenting with beta multiplayer. This is an unofficial system and does not connect to official Dark Souls matchmaking.

[Return to documentation index](../README.md)

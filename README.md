# Dark Souls: Reforged Mobile (DSRM)

**Beyond the Remaster.**

Dark Souls: Reforged Mobile (DSRM) is an unofficial Android-focused remaster-style enhancement of Dark Souls: Remastered, built on kvse's dsr-native compatibility foundation. It executes the original game rather than recreating or reimagining it. Its goal is to preserve the original world and gameplay while improving mobile rendering, performance, controls, gameplay integration and multiplayer through Reforged-specific technology. It is not an official remaster or a new game.

**Game version compatibility:** the native loader supports Switch 1.0.0 and 1.0.3, but advanced game-specific integrations primarily target 1.0.0. Multiplayer gameplay, native runtime diagnostics, native achievement requests and verified regional depth-effect integration are examples of build-specific features. General Vulkan features have separate hardware and runtime requirements; do not assume complete feature parity between versions.

**Official website:** [ribasdev22.github.io/Dark-Souls-Reforged-Mobile](https://ribasdev22.github.io/Dark-Souls-Reforged-Mobile/)

Dark Souls: Reforged Mobile is an independent, unofficial native Android compatibility runtime and enhancement project developed by **RibasDEV22**, formerly known as DSR Native Enhanced. Built on dsr-native by kvse, it extends the native ARM64 runtime with mobile-oriented graphics, performance improvements, customizable controls and an independent multiplayer system.

## Official resources

- [Project website](https://ribasdev22.github.io/Dark-Souls-Reforged-Mobile/)
- [Downloads and release notes](https://github.com/RibasDEV22/Dark-Souls-Reforged-Mobile/releases)
- [Issue tracker](https://github.com/RibasDEV22/Dark-Souls-Reforged-Mobile/issues)
- [Developer — RibasDEV22](https://github.com/RibasDEV22)

## Documentation

[Individual technology reference articles](docs/technologies/README.md) — Markdown editions of the official website technology pages.

| Guide | Topics |
| --- | --- |
| [PlayerMimic](docs/player-mimic.md) | Native remote actors, appearance, movement, layered animation, combat integration and development limitations |
| [Native runtime and launcher](docs/runtime-architecture.md) | ARM64 execution, compatibility layers, gameplay integration, launcher lifecycle, optimization packages and release validation |
| [Multiplayer architecture](docs/multiplayer.md) | Global and LAN networking, Nexus single-master architecture, historical regional relays, peer communication, PlayerMimic, cooperative play, invasions, world synchronization and voice chat |
| [Graphics and performance](docs/graphics-performance.md) | Vulkan, FSR, ESR, Vesper Water, post-processing, frame generation, adaptive output, shader caching and diagnostics |
| [Compatibility and support](docs/compatibility-and-support.md) | Android requirements, game versions, setup, launcher, controls, drivers, achievement notifications, optimization packages and troubleshooting |

## How does Reforged Mobile work?

The project runs the original ARM64 game executable through a native compatibility runtime on ARM64 Android hardware. It supplies platform compatibility and rendering services rather than emulating the entire Nintendo Switch hardware. Users provide their own legally obtained game data.

Reforged extends this foundation with independent systems for graphics, performance and multiplayer. Its multiplayer design combines native character behavior with custom networking, room management and synchronization. It does not use official Dark Souls servers.

## What distinguishes Reforged Mobile from dsr-native?

Reforged Mobile builds on the native execution foundation created by kvse. Its focus is extending that foundation with Android-oriented rendering, scalable performance controls, independent multiplayer and additional player-facing systems. It is neither a reimagining of the game nor merely a graphics mod for flagship phones. It runs the original game and retains the underlying native execution and compatibility foundation. Reforged features are cumulative where supported, not a replacement list that excludes inherited functionality. The project targets a range of compatible mobile hardware; actual performance depends on the GPU, driver, game scene and selected settings.

### Retained foundation and expanded functionality

The following capabilities are present in Reforged development, not exclusive to the upstream project:

| Capability | Reforged Mobile |
| --- | --- |
| Original ARM64 game execution | Retained native compatibility foundation |
| Original gameplay, lighting, audio and cutscenes | Retained, subject to runtime compatibility |
| Physical controllers and touch input | Retained and extended |
| Configurable aspect ratio, render scale and FPS cap | Retained |
| Vulkan presentation and mailbox mode | Retained and refined |
| FSR 1, FXAA, shadow quality | Retained and extended with additional graphics controls |
| Custom Vulkan drivers, including compatible Mesa Turnip drivers | Retained and extended with driver selection and shareable packages |
| Performance diagnostics | Expanded with frame-time, GPU, memory and thermal monitoring |
| Achievement notifications | Reforged bridge with 41 authored presentation definitions; persistent tracking not established |

Upstream support for a feature is not sufficient evidence that the current Reforged release supports it unchanged. External game-mod ZIP installation and dedicated second-screen support have not been verified in the current Reforged documentation. Graphics optimization ZIP packages are a separate feature. Legacy cheat infrastructure exists in the development runtime, but developer-only tooling is not advertised as a public multiplayer feature.

Reforged targets original gameplay compatibility as well as scalable rendering and performance. Cinematic effects are optional enhancements, not the definition of the project. Neither project is established as universally faster or more stable by these documents.

### Graphics and performance

Enhanced Post-Processing includes independent implementations of selected visual effects. The aim is to replace compatible original passes where appropriate rather than simply stack more effects. Vesper Water is an independent scalable water shading system in development. The integrated ReShade-style suite is a development direction, not bundled desktop ReShade. Enhanced Frame Generation and advanced ESR upscaling are partially implemented and experimental. Independent enhanced lighting remains a proposal.

The Vesper Shader Engine, adaptive output, pipeline caching, frame pacing and thermal-aware controls address different sources of rendering cost and stutter. No universal performance advantage over dsr-native is claimed without controlled comparative benchmarks.

### Independent multiplayer

The Nexus architecture replaces the former five-region relay cluster with a single project-operated signaling server. WebRTC supports direct peer connectivity where possible, with optional external TURN for restrictive networks. The host remains responsible for the session; this is not a dedicated world simulation service. Nexus implements revisioned room-directory updates, global presence, temporary session recovery, build compatibility checks and optional external TURN credentials. These server capabilities are distinct from client-side gameplay readiness.

Cooperative gameplay, invasions, PlayerMimic, world events, combat and visual synchronization are active development areas. Text and voice communication are integrated into the multiplayer design. Global service availability and actual feature readiness depend on the installed release. Persistent private worlds are a future direction. Experimental ZeroTier diagnostics and trial paths are not enabled in the documented production configuration.

The server also provides a central announcement service for compatible clients, with localized notices, conditional retrieval and optional persistence.

### Gameplay and mobile ecosystem

Reforged includes development of native-event achievement notifications, with presentation definitions for 41 original IDs. The current bridge is limited to supported 1.0.0 award requests and does not provide persistent unlock tracking or guarantee all achievement conditions. Customizable touch controls, physical controller support, shareable graphics packages, driver selection and performance diagnostics extend the mobile experience.

## Main features

- Configurable Vulkan rendering, resolution scaling, frame pacing and GPU drivers.
- Enhanced bloom, ambient occlusion, depth of field, color grading and Vesper Water.
- Partially implemented experimental ESR image reconstruction and Enhanced Frame Generation.
- Achievement notification bridge under validation, with 41 authored presentation definitions.
- Shareable graphics optimization packages in JSON, TXT and ZIP formats.
- Customizable touch controls, controller support and layout presets.
- Global and local multiplayer, cooperative sessions, invasions and integrated communication under active development.
- Performance monitoring, thermal-aware options and diagnostic logging.

## Development status

The documentation describes the development architecture, not a guarantee that every feature is included in the latest downloadable APK. Consult release notes for release-specific availability.

Reforged Mobile is under active development. Features documented here may exist in development builds before they become available in public releases. Multiplayer combat, world synchronization, visual effects and compatibility are evolving. The enhanced runtime primarily targets Nintendo Switch game version 1.0.0; general loader compatibility also includes 1.0.3. Windows support is experimental.

### Technology status overview

The following describes implementation maturity in development, not release certification.

| Technology | Current status |
| --- | --- |
| Enhanced Post-Processing | Implemented; device-specific validation remains necessary |
| Vesper Water | In development |
| Integrated ReShade-style effects | In development; not desktop ReShade |
| Enhanced Lighting | Proposed |
| Enhanced Frame Generation | Partial / experimental |
| Advanced ESR upscaling | Partial / experimental |
| Nexus single-master signaling | Implemented in the server |
| Revisioned directory and global presence | Implemented in the server |
| WebRTC and optional TURN | Implemented transport foundation |
| ZeroTier integration | Experimental; not enabled in documented production configuration |
| Cooperative world synchronization and PvP | Active development; incomplete validation |
| Persistent private worlds | Proposed |
| Native achievement notifications | Implemented bridge for supported 1.0.0 requests; coverage under validation |
| Shareable optimization packages | Implemented in development launcher |
| Windows support | Experimental |

Implementation status does not establish performance, compatibility with every device, or availability in the latest public APK. The release notes remain the reference for distributed builds.

## Future Source Availability & Attribution

Reforged Mobile is not intended to remain closed-source permanently.

The project is currently developed privately to establish its identity, recognition, and authorship of its original technological contributions.

Once Reforged has established sufficient recognition within the community, the intention is to make its source code publicly available, allowing other developers to study, adapt, reuse, and improve its technologies, provided that appropriate credit is given to the original contributors.

The goal is not technological exclusivity, but recognition, collaboration, and innovation.

No specific release date has been established. Future source availability and reuse terms remain subject to applicable upstream permissions and licensing. This statement is a development intention, not a current software license.

## About the developer and credits

Reforged Mobile is developed independently by RibasDEV22, with a focus on native runtime integration, multiplayer networking, graphics programming and mobile optimization. The project builds on **dsr-native by kvse**. AI-assisted development has been used extensively.

This repository is the official public distribution and documentation repository for Reforged Mobile. Core development is maintained privately. No proprietary game files, keys or private implementation source are distributed here.

Dark Souls: Reforged Mobile is a community project, not affiliated with or endorsed by FromSoftware, Bandai Namco or Nintendo. All respective trademarks and game assets belong to their owners.

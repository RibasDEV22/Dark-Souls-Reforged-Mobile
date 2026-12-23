# Dark Souls: Reforged Mobile (DSRM)

**Beyond the Remaster.**

Dark Souls: Reforged Mobile is an independent, unofficial Android adaptation project developed by **RibasDEV22**, formerly known as DSR Native Enhanced. Built on dsr-native by kvse, it extends the native ARM64 runtime with mobile-oriented graphics, performance improvements, customizable controls and an independent multiplayer system.

## Official resources

- [Project website](https://ribasdev22.github.io/Dark-Souls-Reforged-Mobile/)
- [Downloads and release notes](https://github.com/RibasDEV22/Dark-Souls-Reforged-Mobile/releases)
- [Issue tracker](https://github.com/RibasDEV22/Dark-Souls-Reforged-Mobile/issues)
- [Developer — RibasDEV22](https://github.com/RibasDEV22)

## Documentation

| Guide | Topics |
| --- | --- |
| [Multiplayer architecture](docs/multiplayer.md) | Global and LAN networking, regional relays, peer communication, PlayerMimic, cooperative play, invasions, world synchronization and voice chat |
| [Graphics and performance](docs/graphics-performance.md) | Vulkan, FSR, ESR, Vesper Water, post-processing, frame generation, adaptive output, shader caching and diagnostics |
| [Compatibility and support](docs/compatibility-and-support.md) | Android requirements, game versions, setup, launcher, controls, drivers and troubleshooting |

## How does Reforged Mobile work?

The project runs the original ARM64 game executable through a native compatibility runtime on ARM64 Android hardware. It supplies platform compatibility and rendering services rather than emulating the entire Nintendo Switch hardware. Users provide their own legally obtained game data.

Reforged extends this foundation with independent systems for graphics, performance and multiplayer. Its multiplayer design combines native character behavior with custom networking, room management and synchronization. It does not use official Dark Souls servers.

## Main features

- Configurable Vulkan rendering, resolution scaling, frame pacing and GPU drivers.
- Enhanced bloom, ambient occlusion, depth of field, color grading and Vesper Water.
- Experimental ESR image reconstruction and frame generation.
- Customizable touch controls, controller support and layout presets.
- Global and local multiplayer, cooperative sessions, invasions and integrated communication under active development.
- Performance monitoring, thermal-aware options and diagnostic logging.

## Development status

Reforged Mobile is under active development. Features documented here may exist in development builds before they become available in public releases. Multiplayer combat, world synchronization, visual effects and compatibility are evolving. The enhanced runtime primarily targets Nintendo Switch game version 1.0.0; general loader compatibility also includes 1.0.3. Windows support is experimental.

## About the developer and credits

Reforged Mobile is developed independently by RibasDEV22, with a focus on native runtime integration, multiplayer networking, graphics programming and mobile optimization. The project builds on **dsr-native by kvse**. AI-assisted development has been used extensively.

This repository is the official public distribution and documentation repository for Reforged Mobile. Core development is maintained privately. No proprietary game files, keys or private implementation source are distributed here.

Dark Souls: Reforged Mobile is a community project, not affiliated with or endorsed by FromSoftware, Bandai Namco or Nintendo. All respective trademarks and game assets belong to their owners.

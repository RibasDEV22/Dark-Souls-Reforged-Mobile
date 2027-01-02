# Dark Souls: Reforged Mobile (DSRM)

**Beyond the Remaster.**

Dark Souls: Reforged Mobile (DSRM) is an independently developed, unofficial Android-focused enhancement project built on [kvse's dsr-native compatibility foundation](https://github.com/kvse/dsr-native). It runs the original ARM64 game rather than recreating it, then adds its own Reforged rendering systems, mobile controls, performance tooling and multiplayer stack. The DSRM core implementation and Android application source are publicly maintained in this repository, alongside the project's documentation and release materials. It is not an official port, remaster or new game.

> **Development status matters.** This repository documents the project and its technology; it does not guarantee that every development feature is present in the latest public APK. Check [Releases](https://github.com/RibasDEV22/Dark-Souls-Reforged-Mobile/releases) for the exact contents of each build.

## What makes Reforged different

### Enhanced Vulkan rendering

Reforged extends the native renderer with a mobile-oriented Vulkan pipeline. The aim is to make selected visual systems configurable and to replace compatible effects where a custom path is available, rather than indiscriminately stacking filters over the original image.

- **Enhanced Post-Processing** — a custom presentation pass with filmic color grading, controlled highlight glow and detail options. Fresh configurations enable the Enhanced master setting by default.
- **Enhanced Anti-Aliasing** — FXAA, directional and hybrid spatial filtering options.
- **Enhanced depth effects** — custom screen-space ambient occlusion and depth-of-field paths are available as experimental, build-specific integrations. They are approximations, not ray tracing or exact reproductions of every original effect.
- **Reforged Shadows** — adjustable shadow quality with device- and build-dependent rendering behavior.
- **Vesper Water** — a separate water shading system with configurable quality, surface treatment and fallback for unsupported materials. It remains in development.
- **Vesper Shader Engine** — shader and pipeline preparation intended to reduce avoidable compilation interruptions. Unseen shader variants can still compile during gameplay.

### Upscaling and image reconstruction

Reforged provides more than one reconstruction path, and they should not be confused:

| Technology | Purpose | Status |
| --- | --- | --- |
| FSR 1 | Spatial upscaling from a lower-resolution image, with optional RCAS sharpening | Available in supported builds; optional |
| Enhanced Super Resolution (ESR) — spatial | Reforged edge-aware spatial reconstruction with quality, precision, depth and sharpening controls | Experimental, opt-in and off by default |
| ESR temporal accumulation | Experimental reuse of compatible real-frame history | Separate research path; off by default and not a production-ready temporal upscaler |

ESR's current spatial path is designed around the verified Switch 1.0.0 rendering boundary. It can fall back to the existing presentation path if its own resources or recording are unavailable. It does not invent missing geometry, and its experimental temporal work does not imply native game motion vectors or jitter support.

### Enhanced Frame Generation (EFG)

EFG is an experimental frame-interpolation and presentation system. It captures real rendered frames, estimates image-space motion with a hybrid optical-flow path and may synthesize intermediate presentation images.

A 30 FPS real-frame baseline can target a 60 Hz presentation cadence in a compatible 2× configuration. **This does not turn the game's simulation or input sampling into 60 FPS.** EFG is gated by eligible frames, presentation timing, shader/resource availability and GPU budget. Adaptive quality and fallback logic favor real frames when interpolation cannot be prepared safely.

The launcher exposes quality profiles and 2×, 3× and 4× requests. 3× and 4× are experimental and depend on a compatible display refresh rate and enough GPU headroom. Artifacts, extra latency, heat or no visible improvement are possible on unsupported devices. EFG is off by default; compare real FPS, presentation cadence, frame pacing and responsiveness separately.

### Independent multiplayer

Reforged does not use official Dark Souls matchmaking. Its multiplayer stack separates the **Nexus control plane** from player-to-player gameplay traffic.

- The Nexus service handles room discovery, membership, global presence, signaling and temporary reconnection.
- Rooms are player-hosted. The lobby's admission response is separate from a confirmed gameplay connection.
- The production transport documented for compatible clients is WebRTC data channels, with direct connectivity where possible. STUN assists connection discovery; an external TURN service can relay encrypted traffic on restrictive networks.
- Local-network play supports reachable Wi-Fi and hotspot IP networks without requiring the global service.
- The room model includes password-protected allies and invasion admission, subject to eligibility and capacity.
- Text chat and opt-in voice are designed as peer communication channels, with world, co-op and invader channel preferences.

**The networking foundation is not the same as fully synchronized gameplay.** PlayerMimic, combat outcomes, enemy and item state, invasion behavior, world events and save-safe co-op progression have different maturity levels. Full shared-world progression and persistent dedicated worlds are not claimed as complete. See the [multiplayer guide](docs/multiplayer.md) for boundaries and limitations.

ZeroTier/overlay experiments are not the documented production transport. Do not assume that a diagnostic or trial integration is enabled in a public release.

### Designed for mobile use

- Customizable touch controls, saved layouts and physical controller support.
- Render scale, FPS cap, presentation mode and graphics profiles.
- Frame-time diagnostics, CPU/GPU timing where available, memory and thermal monitoring.
- Shareable graphics profiles in JSON, TXT and ZIP formats, with optional external Vulkan driver packages.
- Android performance and recovery options for device-specific driver behavior.

These options provide control and diagnostics; they are not a promise of a universal FPS gain. Adreno is a primary compatibility target, Xclipse has device-specific tuning, and Mali driver support remains incomplete or experimental depending on the device and driver.

## Compatibility

| Area | Current documented target |
| --- | --- |
| Platform | Android 10+ |
| CPU / ABI | ARM64 |
| Graphics | Compatible Vulkan GPU and driver |
| Memory | More than 6 GB RAM recommended |
| Game version | Loader supports Switch 1.0.0 and 1.0.3; advanced game-specific integrations primarily target 1.0.0 |
| Windows | Experimental development foundation; not a verified playable release |

A device satisfying the baseline requirements is not guaranteed to support every renderer feature. GPU vendor, driver version, memory pressure, refresh rate, game scene and selected quality settings all matter.

## Current service notice

As of **December 29, 2026**, global matchmaking and rooms are temporarily unavailable following the hosting suspension announced on **December 12, 2026**. The project website carries the current notice and expected restoration window; that date is not a guarantee of service availability. Offline play and local-network features do not depend on global matchmaking.

- [Read the live project notice](https://ribasdev22.github.io/Dark-Souls-Reforged-Mobile/#return)
- [Project website](https://ribasdev22.github.io/Dark-Souls-Reforged-Mobile/)

## Documentation

| Guide | What it covers |
| --- | --- |
| [Graphics and performance](docs/graphics-performance.md) | Vulkan, FSR 1, ESR, EFG, post-processing, depth effects, Vesper Water and diagnostics |
| [Multiplayer architecture](docs/multiplayer.md) | Nexus, WebRTC, LAN, room lifecycle, PlayerMimic, communication and synchronization limits |
| [PlayerMimic](docs/player-mimic.md) | Remote character representation, animation, combat presentation and maturity |
| [Native runtime and launcher](docs/runtime-architecture.md) | ARM64 execution, compatibility, launcher layers and configuration lifecycle |
| [Compatibility and support](docs/compatibility-and-support.md) | Requirements, setup, controls, drivers, troubleshooting and safe diagnostics |
| [Technology index](docs/technologies/README.md) | Individual technology references |

Dedicated website pages: [EFG](https://ribasdev22.github.io/Dark-Souls-Reforged-Mobile/enhanced-frame-generation.html) · [ESR](https://ribasdev22.github.io/Dark-Souls-Reforged-Mobile/enhanced-super-resolution.html) · [Nexus](https://ribasdev22.github.io/Dark-Souls-Reforged-Mobile/nexus.html) · [Vesper Water](https://ribasdev22.github.io/Dark-Souls-Reforged-Mobile/vesper-water.html).

## Development status at a glance

| System | Status |
| --- | --- |
| Native ARM64 compatibility runtime | Established foundation; build-specific compatibility still applies |
| Enhanced Post-Processing | Implemented rendering path; ongoing device and scene validation |
| Enhanced Anti-Aliasing | Spatial methods integrated; quality and compatibility vary |
| Enhanced AO / DOF | Experimental native integration; not a universal default guarantee |
| FSR 1 | Optional spatial upscaling path |
| ESR spatial reconstruction | Implemented development path; experimental, opt-in |
| ESR temporal accumulation | Experimental and disabled by default |
| Enhanced Frame Generation | Implemented experimental pipeline; hardware, scene and timing gated |
| Nexus room discovery and signaling | Implemented server foundation |
| WebRTC peer transport and optional TURN | Implemented transport foundation |
| LAN multiplayer | Local-network capability |
| PlayerMimic and gameplay synchronization | Active development; full parity not established |
| Co-op world/save persistence and dedicated worlds | Not claimed as complete |
| Vesper Water | In development |
| Windows | Experimental |

## Releases, issues and project links

- [Download / release notes](https://github.com/RibasDEV22/Dark-Souls-Reforged-Mobile/releases)
- [Report a bug or request a feature](https://github.com/RibasDEV22/Dark-Souls-Reforged-Mobile/issues)
- [Official website](https://ribasdev22.github.io/Dark-Souls-Reforged-Mobile/)
- [Developer](https://github.com/RibasDEV22)

## Credits, game data and project status

Reforged Mobile is independently developed and maintained by **RibasDEV22**. Its native compatibility foundation builds on the work of **kvse's dsr-native**, while DSRM's core implementation, Android application, rendering systems, mobile tooling and multiplayer code are publicly available in this repository. This repository is the canonical public source-code location for DSRM, as well as its documentation and release-facing project material. DSRM is a distinct, independently developed project; it should not be confused with the original dsr-native repository or the unrelated Dark Souls Reforged PC modification. AI-assisted development has been used extensively.

You must provide your own legally obtained game data. This project does not distribute game files, console keys or proprietary game assets. Back up personal saves before testing experimental multiplayer or runtime features.

Reforged Mobile is not affiliated with or endorsed by FromSoftware, Bandai Namco or Nintendo. All trademarks and original game assets belong to their respective owners.

## License and reuse

Original DSRM materials in this repository are licensed under the **PolyForm Noncommercial License 1.0.0**. You may use, modify and redistribute those materials only for permitted noncommercial purposes. Commercial use requires separate prior written permission from the relevant copyright holder.

When redistributing any covered material, include the complete license text (or its official URL) and preserve the `Required Notice:` line in [LICENSE](LICENSE), together with all applicable upstream copyright and author notices. The required notice identifies DSRM and its DSRM-Core origin; do not remove or misrepresent third-party attribution.

This license does **not** grant rights to Dark Souls game files, proprietary assets, trademarks, or third-party components. Such materials remain subject to their respective owners' terms and licenses. The PolyForm Noncommercial License is not an OSI-approved Open Source license because it restricts commercial use.

See the complete [LICENSE](LICENSE) and the [official PolyForm text](https://polyformproject.org/licenses/noncommercial/1.0.0).

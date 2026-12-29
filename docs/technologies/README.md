# Reforged technology documentation

Public technical descriptions of the development architecture. Implementation does not imply availability in a distributed release. See [release notes](https://github.com/RibasDEV22/Dark-Souls-Reforged-Mobile/releases).

- [player mimic](player-mimic.md)
- [enhanced frame generation](enhanced-frame-generation.md)
- [enhanced super resolution](enhanced-super-resolution.md)
- [vesper water](vesper-water.md)
- [nexus](nexus.md)
- [occlusion culling](occlusion-culling.md)

- [Reforged post-processing and future ReShade-style suite](enhanced-post-processing.md)

- [Enhanced depth effects: AO and DOF](enhanced-depth-effects.md)

- [Enhanced Anti-Aliasing — nine quality configurations](enhanced-anti-aliasing.md)

- [Vesper Shader Engine](vesper-shader-engine.md)

- [Vulkan and CPU optimization](vulkan-optimization.md)

- [Drivers, presets and diagnostics](drivers-and-diagnostics.md)

- [Native execution and compatibility](native-execution.md)

- [Launcher and configuration lifecycle](launcher.md)

- [Shareable optimization packages](optimization-packages.md)

- [Reforged achievement notifications](achievement-notifications.md)

- [Launcher and controls](mobile-controls.md)

- [PlayerMimic combat authority](combat-authority.md)
- [Native paired actions and defensive animation](paired-actions.md)

- [Reforged Motion Blur](motion-blur.md)
- [Reforged Shadows](reforged-shadows.md)
- [Live Graphics Settings](live-graphics.md)
- [Enhanced Temporal Core](enhanced-temporal-core.md)

- [ESR — eight-module technical reference](esr/README.md)

## Feature status notes

- **FSR 1** is the existing optional spatial upscaler. **ESR** is a separate Reforged spatial reconstruction path, experimental and off by default.
- ESR temporal history / accumulation is a separate experimental path and must not be presented as a generally available temporal upscaler.
- **Enhanced Frame Generation** is experimental presentation interpolation. A 2× 30-to-60 target refers to display presentation, not a doubled game simulation or input rate. 3× and 4× remain experimental.
- **Nexus** is the room, presence and signaling control plane. Compatible gameplay clients use WebRTC peer channels; STUN and optional external TURN assist connectivity. ZeroTier is not the documented production transport.
- Room admission, a connected peer channel, PlayerMimic rendering and complete shared-world progression are separate milestones. Full enemy, boss, item, combat and save synchronization is not established.

Always check the release notes for what is actually included in a distributed APK.

## Additional guides

- [Runtime architecture](../runtime-architecture.md)
- [Graphics and performance](../graphics-performance.md)
- [Multiplayer](../multiplayer.md)
- [Compatibility and support](../compatibility-and-support.md)
- [PlayerMimic detailed guide](../player-mimic.md)

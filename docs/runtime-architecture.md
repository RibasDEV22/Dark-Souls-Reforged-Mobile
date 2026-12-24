# Native runtime and launcher architecture

Reforged Mobile extends the dsr-native foundation by kvse. It is an unofficial compatibility project, not an official Android port or a full Nintendo Switch hardware emulator. Users supply their own legally obtained game data.

## Architectural layers

| Layer | Responsibility |
| --- | --- |
| Launcher | Configuration, game selection, input layout, graphics profiles and multiplayer interface |
| Native ARM64 runtime | Execution of the original game image and compatible platform services |
| Graphics backend | Translation of supported graphics operations to Vulkan and Android presentation |
| Runtime integration | Build-specific game behavior, player state and native event integration |
| Reforged enhancements | Graphics, performance, player-facing systems and independent multiplayer |
| Nexus | External discovery, presence, session membership and peer signaling |

These layers are a conceptual overview rather than a complete source-level specification.

```mermaid
flowchart TD
    L[Launcher] --> R[Native runtime]
    R --> G[Original game execution]
    R --> V[Vulkan backend]
    G --> I[Reforged gameplay integration]
    I --> P[Peer multiplayer]
    L --> N[Nexus signaling]
    P --> N
    V --> D[Android display]
```

## Native execution and compatibility

The original ARM64 executable runs within a compatibility runtime on supported ARM64 devices. Native CPU execution avoids the need to translate the entire instruction stream between different CPU architectures, but operating-system services, graphics, audio, input and other platform behavior still require compatibility work. This is not equivalent to having the original game source code or an official Android build.

Game updates can change executable layouts and native behavior. Build-specific integrations must therefore be validated independently of basic loading compatibility. The enhanced runtime primarily targets version 1.0.0; loader support for 1.0.3 does not imply feature parity.

### Version-specific feature support

Switch 1.0.0 is the primary target for advanced native gameplay integration, including multiplayer synchronization, runtime diagnostics and native achievement request observation. The verified regional AO/DOF integration also targets this build. Switch 1.0.3 remains supported by the general loader, but equivalent advanced integration is not established. Renderer-level features are separately gated by compatible graphics resources and GPU capabilities. A setting appearing in the launcher does not prove that its native integration is active.

## Gameplay integration

Reforged aims to preserve the original game as the source of character behavior and world rules where possible. Native event integration supports selected gameplay observations and actions, while custom systems bridge behavior not covered by the compatibility foundation.

PlayerMimic represents remote participants. Network admission, character representation, combat outcomes and visual effects are distinct responsibilities. A remote character appearing correctly does not establish that every gameplay interaction is synchronized.

Cross-map joining uses native loading behavior rather than merely placing a character at coordinates belonging to another map. Completion depends on world readiness and a valid local character. This development path requires device validation, and native loading may affect personal checkpoint state. Back up saves before multiplayer experiments.

## Launcher and configuration lifecycle

The launcher separates settings that can be applied during gameplay from settings that require native resource initialization. Supported live graphics edits are applied at appropriate rendering boundaries. Driver selection, internal resolution and some memory or resource settings require restart.

Touch controls, controller support and configurable layouts adapt the original game to mobile input. Desktop keyboard and mouse integration remains experimental.

## Shareable optimization packages

Optimization packages allow players to exchange graphics configurations without exchanging save data. JSON and TXT carry settings; ZIP can optionally include a selected external Vulkan driver. Import previews, value validation and local undo snapshots help manage configuration changes. Unrelated multiplayer and developer settings are excluded.

External GPU drivers are native executable code. Importing a package is not proof that its driver is trustworthy or compatible. Use trusted sources and review settings before applying them. Optional device metadata describes compatibility context rather than unique device identifiers.

## Diagnostics and release lifecycle

Performance diagnostics distinguish presentation cadence, real frame intervals, CPU and GPU timing where available, and memory or thermal conditions. A diagnostic result is specific to the tested build, device and workload.

Development commits, successful compilation, device validation and public distribution are separate milestones. A feature can exist in development without being ready for a public APK. Consult release notes and report reproducible issues with build and device information, excluding private saves, credentials and personal identifiers.

Windows support is an experimental extension of the shared runtime, not an assertion of Android feature parity.

## Related documentation

- [Graphics and performance](graphics-performance.md)
- [Multiplayer and Nexus](multiplayer.md)
- [Compatibility and support](compatibility-and-support.md)
- [Documentation index](../README.md)

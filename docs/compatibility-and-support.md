# Compatibility, setup and support

## Requirements

Android 10 or newer, an ARM64 device and a compatible Vulkan GPU are the documented baseline. More than 6 GB RAM is recommended. Adreno is a primary compatibility target; Xclipse has device-specific tuning, and Mali support remains incomplete. Actual performance varies.

The loader documents support for Nintendo Switch game versions 1.0.0 and 1.0.3. Enhanced runtime features, especially multiplayer, primarily target 1.0.0. Windows x64 work is experimental and is not a verified playable release.

## Getting started

Download a published build from the official GitHub Releases page. Supply your own legally obtained compatible game data; the project does not distribute the game, keys or copyrighted game assets. Follow the launcher prompts to select your local game data. Back up your saves before updating or using experimental features.

## Launcher and controls

The Android launcher provides graphics, GPU driver, language and control settings. Touch controls can be customized and layouts saved as presets. Physical controllers are supported. Some settings apply immediately; others require restarting. The launcher includes update and multiplayer build compatibility notices.

## Reforged achievement notifications

The project develops an independent achievement presentation system for the Switch version, which has no native platform trophy service. The implementation defines presentation labels for 41 original achievement IDs and listens for native game award requests on the supported 1.0.0 build. A notification is displayed when a supported request reaches the bridge; repeated requests for the same ID are suppressed within a running game.

This is not a synthetic achievement generator, a persistent trophy account, or a guarantee that all 41 conditions are present in the installed Switch data. The original game request remains intact. The current notification bridge does not write unlock state to saves or synchronize achievements online. The 1.0.3 bridge is not enabled. Retail device validation of trigger coverage and progress behavior remains necessary.

Development tooling also supports per-achievement visual profiles and inspection of local award evidence. This tooling is not a public gameplay feature. A discovered reference or preview is not proof of an earned achievement.

## Shareable graphics optimization packages

The development launcher supports importing and exporting graphics settings as JSON, TXT or ZIP. ZIP packages can optionally include a selected external Vulkan driver. Settings-only packages allow players to share configurations without redistributing game files.

Imports validate recognized settings, preview changes, preserve unrelated settings and provide a local undo snapshot. Save data, game paths, multiplayer settings and developer access are excluded. Some changes require restarting the game. Driver files are native executable code: only use trusted, compatible drivers; importing a package does not certify its safety or compatibility.

Optional device metadata helps contextualize a preset, but a configuration that works well on one device may not work well on another. Review the metadata before sharing. The format is not a general-purpose shader or plugin distribution system.

## Performance diagnostics and recovery

The runtime provides compact FPS monitoring and more detailed diagnostics including frame times, CPU and GPU timings where available, memory usage and battery temperature. A benchmark mode records a short gameplay interval; compare equivalent scenes and settings rather than relying on peak FPS.

Recovery options and conservative graphics settings can help diagnose incompatible drivers or presentation modes. Keep personal saves backed up and use the official release channel. Experimental Windows support is a separate development effort and is not a verified playable desktop release.

## Troubleshooting

For rendering glitches, try the system GPU driver, conservative graphics settings and a restart. For multiplayer problems, confirm identical compatible launcher builds and game versions, check network reachability and verify that the relevant service is available. Do not assume a beta feature is stable merely because its setting is present.

Report reproducible issues through GitHub Issues with device model, Android version, GPU, game version, launcher version, settings, reproduction steps and expected versus observed behavior. Review diagnostic logs before sharing: remove personal information, network addresses, credentials and private file paths. Never attach game files or keys.

[Return to documentation index](../README.md)

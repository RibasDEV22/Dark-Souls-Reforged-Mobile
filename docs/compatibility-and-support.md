# Compatibility, setup and support

## Requirements

Android 10 or newer, an ARM64 device and a compatible Vulkan GPU are the documented baseline. More than 6 GB RAM is recommended. Adreno is a primary compatibility target; Xclipse has device-specific tuning, and Mali support remains incomplete. Actual performance varies.

The loader documents support for Nintendo Switch game versions 1.0.0 and 1.0.3. Enhanced runtime features, especially multiplayer, primarily target 1.0.0. Windows x64 work is experimental and is not a verified playable release.

## Getting started

Download a published build from the official GitHub Releases page. Supply your own legally obtained compatible game data; the project does not distribute the game, keys or copyrighted game assets. Follow the launcher prompts to select your local game data. Back up your saves before updating or using experimental features.

## Launcher and controls

The Android launcher provides graphics, GPU driver, language and control settings. Touch controls can be customized and layouts saved as presets. Physical controllers are supported. Some settings apply immediately; others require restarting. The launcher includes update and multiplayer build compatibility notices.

## Troubleshooting

For rendering glitches, try the system GPU driver, conservative graphics settings and a restart. For multiplayer problems, confirm identical compatible launcher builds and game versions, check network reachability and verify that the relevant service is available. Do not assume a beta feature is stable merely because its setting is present.

Report reproducible issues through GitHub Issues with device model, Android version, GPU, game version, launcher version, settings, reproduction steps and expected versus observed behavior. Review diagnostic logs before sharing: remove personal information, network addresses, credentials and private file paths. Never attach game files or keys.

[Return to documentation index](../README.md)

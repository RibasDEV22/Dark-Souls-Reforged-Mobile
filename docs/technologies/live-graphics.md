# Live Graphics Settings

Dark Souls: Reforged Mobile — development technology reference.

Supported settings are queued and applied together at a safe frame boundary. Since the existing menu pauses guest execution, changes become visible after returning to gameplay. Presets can combine live and restart-required settings.

Live controls include supported optional native effects, Enhanced effects, FXAA, FSR and sharpening, color grading, HUD sharpness, anisotropy, selected Vulkan policies, presentation modes and adaptive output. Optional native effects require recognized game builds; essential composition is preserved.

True guest resolution and aspect ratio, shadow-map quality, driver selection, texture policies and initialization-dependent settings still require reinitialization. Output scaling is not the same as internal game resolution. First use of a setting may trigger pipeline compilation. Device and game-version validation remain necessary.

[Technology index](README.md) · [Graphics guide](../graphics-performance.md)

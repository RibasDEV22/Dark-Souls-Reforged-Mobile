# Launcher and configuration lifecycle

The launcher separates settings that can be applied during gameplay from settings that require native resource initialization. Supported live graphics edits are applied at appropriate rendering boundaries. Driver selection, internal resolution and some memory or resource settings require restart.

Touch controls, controller support and configurable layouts adapt the original game to mobile input. Desktop keyboard and mouse integration remains experimental.

---

This article documents the development architecture, not a guarantee of public release availability.

[Full source guide](../runtime-architecture.md) · [Technology index](README.md)

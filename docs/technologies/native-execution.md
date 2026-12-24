# Native execution and compatibility

The original ARM64 executable runs within a compatibility runtime on supported ARM64 devices. Native CPU execution avoids the need to translate the entire instruction stream between different CPU architectures, but operating-system services, graphics, audio, input and other platform behavior still require compatibility work. This is not equivalent to having the original game source code or an official Android build.

Game updates can change executable layouts and native behavior. Build-specific integrations must therefore be validated independently of basic loading compatibility. The enhanced runtime primarily targets version 1.0.0; loader support for 1.0.3 does not imply feature parity.

### Version-specific feature support

Switch 1.0.0 is the primary target for advanced native gameplay integration, including multiplayer synchronization, runtime diagnostics and native achievement request observation. The verified regional AO/DOF integration also targets this build. Switch 1.0.3 remains supported by the general loader, but equivalent advanced integration is not established. Renderer-level features are separately gated by compatible graphics resources and GPU capabilities. A setting appearing in the launcher does not prove that its native integration is active.

---

This article documents the development architecture, not a guarantee of public release availability.

[Full source guide](../runtime-architecture.md) · [Technology index](README.md)

# Reforged Achievement Studio

Android-only developer preview. Open Runtime Panel / UI Research / Achievement Studio, load a preset or edit the controls, then Preview in game. No guest calls, hooks, save changes, unlock registration, network or engine integration. Preview names and vector artwork are illustrative and not a native achievement ID catalog.

- Independent, non-focusable and non-touchable application panel, cutout-aware anchoring.
- Two independent original vector emblems; optional caller-provided bitmap artwork via Spec.
- Eight FX families, custom accent, tier, text, icon/seal, timing, position, scale, opacity, motion, particle count, intensity and speed; frame/ornament/icon/seal/caption toggles.
- Monotonic frame timing, capped 120 particle slots, bounded 8 pending previews, residual particles after plate exit, reduced-motion mode, no idle render loop.
- Preview is developer-gated and cleared with the existing UI lab lifecycle. No public setting or automatic banner.
- Configurations are in-memory for this lab instance. Audio and official icon assets are intentionally not included.

Manual Android validation: use developer mode, open the studio, preview each preset, vary all sliders, test reduced motion and zero particles, verify input remains responsive, background/resume, revoke developer grant, rotate/change resolution and repeat. Verify that existing pickup and multiplayer banners behave unchanged. No Android device validation implied by this document.

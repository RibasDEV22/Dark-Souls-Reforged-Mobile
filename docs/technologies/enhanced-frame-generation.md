# Enhanced Frame Generation (EFG)

Enhanced Frame Generation is an experimental Reforged presentation feature. It attempts to synthesize intermediate images between real rendered frames so that a compatible display can receive a more frequent presentation cadence.

## How it works

The current development pipeline is organized around four responsibilities:

1. **Capture real frames.** The Vulkan renderer retains compatible real-frame color history at the presentation boundary. A generated image is not treated as a new source frame for the next interpolation pair.
2. **Estimate motion.** A hybrid image-space optical-flow path compares consecutive frames, using reduced-resolution luminance, local matching and camera-motion candidates. Some quality profiles also validate motion in the reverse direction and use verified depth where available.
3. **Reconstruct a midpoint.** The renderer uses the estimated motion and confidence checks to build one or more intermediate presentation images. Uncertain or invalid regions should favor real-frame output rather than forced synthesis.
4. **Schedule presentation.** FIFO/display timing, resource readiness, adaptive GPU budget and recovery state decide whether generated output is eligible. If preparation fails or the frame is not eligible, the regular real frame remains the fallback.

This is not native per-object motion-vector interpolation. Image-space flow can be uncertain when objects appear or disappear, when depth ordering changes, when particles or transparency move, and around camera cuts or UI boundaries.

## 30 FPS real rendering and 60 Hz presentation

A 2× configuration can target a 60 Hz presentation cadence from a 30 FPS real-frame baseline when the device, display timing and generated frames are all eligible. That is a presentation target, not a guarantee.

Generated images do **not** increase the game's simulation rate, physics updates or input sampling frequency. A counter showing a higher presentation rate should not be reported as the same thing as higher real game FPS.

The Android settings expose an enable switch, quality ceiling and requested multiplier. 2× is the baseline request. 3× and 4× are experimental modes that require compatible refresh timing and sufficient GPU headroom; the runtime may reduce the requested multiplier or fall back.

## Mobile safeguards

The implementation contains reusable GPU resources, queued work on the renderer's existing command path, profiling hooks and adaptive quality policies. Sustained GPU overload can lower quality or suspend interpolation. Memory pressure, missing history, world transitions, paused gameplay and other ineligible states can return to ordinary presentation.

These safeguards are intended to avoid blocking the normal rendering path. They do not prove a performance gain on a given phone. Motion estimation and synthesis add GPU work, memory traffic and potentially latency.

## Quality, limitations and testing

Possible artifacts include ghosting, warping or unstable edges around moving characters, effects, thin geometry, occlusion boundaries and interface composition. A higher multiplier can magnify these problems or exceed the display's supported refresh rate.

EFG is off by default and remains experimental. Validate it on the exact device, GPU driver, game build and scene. Compare:

- Real rendered FPS and simulation/input responsiveness.
- Display presentation cadence and frame-time consistency.
- Image artifacts during motion and camera rotation.
- GPU time, memory pressure, battery temperature and sustained behavior.

No universal FPS improvement, lower latency or compatibility with every Android GPU is claimed.

## Related documentation

- [Graphics and performance](../graphics-performance.md)
- [Enhanced Super Resolution](enhanced-super-resolution.md)
- [Public release notes](https://github.com/RibasDEV22/Dark-Souls-Reforged-Mobile/releases)
- [Technology index](README.md)

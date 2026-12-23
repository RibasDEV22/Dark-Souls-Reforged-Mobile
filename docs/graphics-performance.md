# Graphics and performance

Reforged Mobile extends the dsr-native foundation with configurable Vulkan rendering, mobile-oriented performance controls and experimental visual enhancements.

## Rendering and reconstruction

Render scale controls internal 3D resolution. Presentation resolution controls the final displayed image. FXAA, FSR 1 and adjustable RCAS sharpening provide options for balancing image quality and cost. Experimental ESR reconstruction offers spatial and optional temporal processing on compatible frames, with fallback when required resources are unavailable.

## Reforged visual effects

- Mobile bloom spreads bright highlights at reduced resolution.
- Enhanced ambient occlusion adds depth-based contact shading.
- Enhanced depth of field provides configurable focus effects.
- Color grading, vignette and subtle camera motion blur adjust the presentation.
- Vesper Water, adapted from Lite Core technology, adds configurable surface waves, tint and reflection enhancements. Low through Ultra presets trade visual complexity for performance. Unsupported surfaces can retain original water.
- Experimental frame generation estimates intermediate frames from a 30 FPS gameplay baseline. Displayed frame rate is not equivalent to simulation rate; artifacts and additional latency are possible.

Effects depend on game version, driver support and verified rendering resources. A visible setting does not guarantee that its effect is active in every scene.

## Performance systems

Pipeline caching reduces repeated shader preparation work. Adaptive output can lower presentation resolution and bypass expensive processing under sustained GPU pressure, then restore quality when headroom returns. Compatible hardware can use reduced shading rates for eligible geometry while protecting UI and sensitive rendering passes.

Frame pacing, presentation modes, FPS caps, thermal-aware limits and low-latency options help balance responsiveness, heat and sustained performance. Custom GPU drivers are supported on compatible devices. Driver packages are not universally interchangeable.

## Diagnostics and tuning

The performance overlay can display FPS, frame times, 1% lows, CPU/GPU timing where available, memory usage and battery information. Start with a conservative preset, change one setting at a time and compare the same area. Lower render scale or expensive effects if frame times are unstable. Allow the device to cool if it becomes unusually hot.

Performance depends on hardware, scene, driver and settings; no universal 60 FPS guarantee is made.

[Return to documentation index](../README.md)

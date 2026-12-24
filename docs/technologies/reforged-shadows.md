# Reforged Shadows

Dark Souls: Reforged Mobile — development technology reference.

The V1.3 development receiver backend is active from startup, while the original shadow atlas generation, quality controls (including Off) and compatibility fallbacks remain intact.

The receiver filter extends reference percentage-closer filtering with a deterministic analytic cross filter. It reuses reference comparisons and adds a bounded number of depth comparisons on eligible shader instructions. Additional samples respect atlas boundaries. Lower effective quality presets use a small softening radius; the highest preset retains reference filtering.

The method is not a physical penumbra simulation or a blocker search. It does not replace original shadow-map generation, lighting or depth effects. Thin shadow features may soften and GPU cost can increase. A reported visual match for an earlier version on Xclipse/RADV was observational, not pixelwise proof. Controlled device comparisons remain necessary.

[Technology index](README.md) · [Graphics guide](../graphics-performance.md)

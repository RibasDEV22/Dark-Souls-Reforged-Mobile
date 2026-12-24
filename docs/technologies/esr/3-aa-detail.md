# ESR Module 3 — Anti-aliasing and detail

Spatial v2 uses the source lattice, coherent diagonal interpolation and monotone cubic correction. Corrections vanish at shared cell boundaries, preserving native samples and avoiding overshoot. Independent live AA and sharpness controls adjust coverage and detail. Maximum reconstruction reads are 5/9/13/13 color and 0/0/4/4 depth across quality levels, excluding composite effects. These are instruction counts, not bandwidth benchmarks.

Development architecture; public APK availability and device performance are not certified.

[ESR module index](README.md)

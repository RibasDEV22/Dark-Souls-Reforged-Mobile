# Reforged post-processing and future ReShade-style suite

Existing enhanced effects include bloom, ambient occlusion, depth of field, color grading, vignette and subtle camera motion blur. Bloom spreads bright highlights; ambient occlusion emphasizes contact shading; depth of field changes perceived focus; grading adjusts color and contrast. These are separate effects with different costs.

The planned integrated ReShade-style suite aims to unify these controls into a modular, mobile-aware visual pipeline. This is a roadmap, not a claim that desktop ReShade is bundled or that its add-ons are compatible. Proposed priorities include configurable effect ordering, independent quality controls, reusable presets, predictable color handling and adaptive performance budgets. Applying ambient occlusion before optical blur is a design goal where appropriate. Interface and title screens must remain protected from unintended full-screen blur.

### Effect-specific optimization

Development includes low-resolution bloom extraction and blur, reusable intermediate buffers and pre-interface composition. Enhanced depth effects use depth-aware reconstruction where compatible; their ambient occlusion and focus approximations are not necessarily equivalent to the original game's algorithms. Independent effect controls allow comparisons without disabling unrelated native effects. Optional adaptive brightness is an experimental display-space adjustment, not a replacement for native HDR exposure.

---

This article documents the development architecture, not a guarantee of public release availability.

[Full source guide](../graphics-performance.md) · [Technology index](README.md)

[Home](./) · [Technologies](technology.html)

# Enhanced Occlusion Culling

Enhanced Occlusion Culling: technical documentation for Dark Souls: Reforged Mobile (DSRM) by RibasDEV22. Development status is distinct from public APK availability.

## Enhanced Occlusion Culling

Unlike ambient occlusion, which changes shading, occlusion culling attempts to avoid rendering geometry that is hidden. Reforged's temporal implementation uses recent GPU visibility-query evidence for eligible opaque draws. Missing, stale or inconclusive evidence preserves normal rendering. Sensitive depth-producing, transparent, water and other unsupported draws are excluded.

Off, Adaptive and Performance modes balance query and CPU bookkeeping costs. Work is bounded per frame, and the system can suspend itself when culling yields too little benefit. No additional blocking query waits are intended. Recent visibility is not proof of current visibility: moving occluders and camera transitions can produce brief disocclusion artifacts. The current system is not hierarchical-Z or BVH culling. It is incompatible with the skip-prepass path; compare identical scenes with culling off and on before drawing performance conclusions.

[Full source documentation](https://github.com/RibasDEV22/Dark-Souls-Reforged-Mobile/blob/main/docs/graphics-performance.md) · [Technology index](technology.html)

[Documentation index](README.md)

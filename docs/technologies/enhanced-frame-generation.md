[Home](./) · [Technologies](technology.html)

# Enhanced Frame Generation (EFG)

Enhanced Frame Generation (EFG): technical documentation for Dark Souls: Reforged Mobile (DSRM) by RibasDEV22. Development status is distinct from public APK availability.

## Enhanced Frame Generation (EFG)

EFG is a partially implemented, experimental presentation technology intended to estimate intermediate images between real rendered frames. A 30 FPS baseline can theoretically produce a 60 FPS presentation cadence, but the simulation and input sampling do not become 60 FPS simply because extra images are displayed.

Development has addressed final-color capture, FIFO presentation phases, recovery, asynchronous GPU profiling, adaptive budgets and mobile shader efficiency. The goal is smooth delivery rather than merely increasing an FPS counter. Generated frames can contain artifacts around moving characters, particles, occlusion boundaries and interface elements. Additional GPU work and latency may outweigh benefits on slower devices.

The experimental architecture separates real-frame capture, motion estimation, intermediate-image synthesis and presentation scheduling. Hybrid optical flow estimates image-space movement from consecutive frames. Confidence and quality checks are important when movement cannot be reliably inferred. Resource pressure, invalid history and failed preparation must favor real-frame presentation rather than forcing synthetic output. These are implemented development components and safeguards, not proof of production-ready interpolation.

Use a stable baseline before enabling EFG. Compare frame pacing, responsiveness and heat, not just displayed FPS. Frame duplication is not equivalent to interpolation. Public availability and quality remain build-dependent.

[Full source documentation](https://github.com/RibasDEV22/Dark-Souls-Reforged-Mobile/blob/main/docs/graphics-performance.md) · [Technology index](technology.html)

[Documentation index](README.md)

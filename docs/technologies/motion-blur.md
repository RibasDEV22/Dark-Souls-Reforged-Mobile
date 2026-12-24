# Reforged Motion Blur

Dark Souls: Reforged Mobile — development technology reference.

An optional camera-motion effect integrated into the existing pre-HUD Vulkan composite. Off, Low (default), Medium and High are live settings. The filter uses symmetric center-weighted color sampling, with up to two, four or six additional bilinear samples respectively. Static or invalid camera observations bypass the effect.

It uses angular camera motion rather than per-object velocity, depth reprojection or frame history. Camera cuts, stalls, invalid observations and projection changes are rejected. No additional render pass or velocity buffer is required. Native FX and certain development visual modes suppress the effect.

Device validation remains necessary for direction, quality, GPU cost and interaction with FSR, AO, DOF, lock-on and menus. Sample counts are not measured performance gains.

[Technology index](README.md) · [Graphics guide](../graphics-performance.md)

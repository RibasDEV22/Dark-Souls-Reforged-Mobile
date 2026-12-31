# EFG optical flow provenance
- ZeroFG RC4 (MIT): adapted Rec.709 luminance helper from legacy/rc4/shaders/rc3/rc3_common.glsl (blob 9d73eb764943444ce7704f267abdf34192d4dd4c), using bilinear pair downsampling. See LICENSE-ZeroFG.txt.
- AMD FidelityFX SDK v1.1.4 (MIT): design reference sdk/include/FidelityFX/gpu/opticalflow/ffx_opticalflow_compute_optical_flow_v5.h (blob 9c1b522b6dbc5657556146af090bb414155bfa32). Independently implemented scalar GLSL search, no copied wave code. See LICENSE-FidelityFX.txt.
- Remaining algorithms and host code are DSRM implementations. Neither SDK nor RC4 engine is vendored. Retain the applicable notices when distributing adapted code.

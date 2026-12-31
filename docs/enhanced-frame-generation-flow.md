# Enhanced Frame Generation — module 2: hybrid optical flow
The existing experimental FG toggle selects the new pipeline when shader
modules, image allocation and recording succeed. Legacy flow remains the
automatic fallback; no separate user-selectable Legacy option is added.

1. Pack current/previous Rec.709 luminance into a quarter-resolution RG8
   target (RGBA8 fallback). Four bilinear samples per plane.
2. Search at 1/(3*divisor) resolution, in source-pixel units bounded to
   +/-96 per axis. Refine at 1/divisor using local SAD and camera candidates
   accepted by photometric matching. FP32 coordinates, mediump cost/color.
3. Divisors 8/12 run reverse flow and consistency; divisor 16 skips reverse.
   Verified current depth optionally reduces confidence near edges.
4. Prefer RGBA16F color attachment, fallback RGBA8, exact stationary zero
   in UNORM. Legacy encoding remains supported in the midpoint shader.
5. Renderer-owned reusable scratch images, existing ordered queue and
   retirement mechanism. No new mandatory Vulkan features.

Local confidence is not full global scene-cut detection, previous-depth
reconstruction, disocclusion synthesis or native per-object vectors. Camera
seed is evaluated with both Y signs. Logs distinguish hybrid and legacy pairs.
Six reduced-resolution flow passes replace the old single flow pass in the
higher profiles; four in low mode. No GPU speed claim before profiling.
Host tests cover geometry/encoding; CMake compiles shaders on Android build.

# ESR Module 6 — Optical temporal accumulation

Experimental, default-off temporal reconstruction uses consecutive real frames, bidirectional optical flow and current/previous verified depth on supported pre-HUD paths. Spatial output remains the fallback. Reprojected history is rejected for low confidence, depth or color mismatch and clipped to current neighborhood bounds. No fabricated jitter or native motion vectors are used. Enhanced DOF and motion blur bypass temporal accumulation. This is not true jittered temporal supersampling.

Development architecture; public APK availability and device performance are not certified.

[ESR module index](README.md)

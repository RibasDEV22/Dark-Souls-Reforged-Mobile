# Enhanced Anti-Aliasing — nine quality configurations

| Method | Low | Medium | High |
| --- | --- | --- | --- |
| FXAA / Edge Search | Lower-cost edge filtering | Balanced edge filtering | Higher-quality edge search |
| Directional AA | Basic directional filtering | Balanced directional filtering | Higher-quality directional filtering |
| Hybrid AA | Lower-cost combined filtering | Balanced combined filtering | Higher-quality combined filtering |

FXAA / Edge Search extends the inherited image-space edge filtering approach. Directional AA uses edge orientation to guide spatial smoothing. Hybrid AA combines spatial filtering strategies. Each family offers three quality settings, with Off as a separate option. Higher quality is intended to trade additional filtering work for improved edge treatment, not guarantee a better result in every scene.

These filters operate on current-frame imagery, not multisampled geometry or temporal history. They can reduce visible stair-stepping but cannot recover all subpixel detail or eliminate temporal shimmer. Fine foliage, thin geometry and moving edges remain useful comparison cases.

ESR separately includes experimental diagonal edge coverage and reconstruction controls; this is not a fourth standalone AA family. FSR 1 and RCAS are reconstruction and sharpening technologies, not additional standalone AA methods.



Reforged extends the inherited FXAA path with directional and hybrid spatial filters, each with multiple quality levels. Compatible composition can combine AA and depth effects without a dedicated AA intermediate. These are spatial methods, not TAA, MSAA or SMAA. Existing FXAA remains a compatibility fallback.

---

This article documents the development architecture, not a guarantee of public release availability.

[Full source guide](../graphics-performance.md) · [Technology index](README.md)

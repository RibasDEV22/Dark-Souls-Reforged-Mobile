# EFG module 3 — reconstruction
Uses the existing module 2 validated forward and optional raw reverse fields.
The scene pass produces a 1x1 RGBA8 diagnostic/guard (cut score, raw residual,
compensated residual, motion support), using 64 luma observations with
photometric correlation and motion support. It never reads back to CPU.
Cut scores >=0.65 output current real pixels; intermediate scores blend
toward current. A cut still queues a midpoint presentation; it is a held
real image, not a genuinely synthesized intermediate. Scheduler and accurate
presented-frame classification remain separate work.

The reconstruction pass inverts each domain's warp with a fixed-point
sample, checks bounds, validates reverse against forward and uses
confidence/photometric agreement to combine both endpoints. A conditional
neighbor repair fills low-confidence holes only when both warped colors agree
and the current edge is preserved. Otherwise prefer one trustworthy endpoint
or a real pixel rather than blending unrelated objects. This is conservative
image-based hole repair, not exact geometric disocclusion: previous depth and
object motion vectors have not been captured. HUD remains composed separately.

No new queue, compute feature or full-size intermediate allocation. One
additional 1x1 pass, new full-size reconstruction replaces the old midpoint
pass. Five sampled bindings (within Vulkan minimum per-stage limits); existing
post passes keep their original descriptor writes. If reconstruction module
or scene pass cannot be recorded, the hybrid midpoint shader remains available.
The existing switch is the only activation path; phase is currently 0.5.
The GPU cut thresholds and visual quality require device validation, including
rapid pans, loading, fades, particles and HUD edges. CPU tests cover reference
scalar policy, not shader execution or output fidelity.

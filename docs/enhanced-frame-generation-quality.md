# EFG module 6 — presets and multipliers
Settings are live and persist through the existing settings.txt path.
FG remains disabled by default. Quality: 0 Adaptive, 1 Eco, 2 Performance,
3 Quality, 4 Legacy. Adaptive and Quality use the existing finest supported
grid (divisor 8); Performance and Eco impose lower cost ceilings. Every
preset remains subject to overload protection; Legacy uses the original
optical flow and midpoint, only at 2x. No fixed preset can defeat suspension.

Multiplier: 2, 3 or 4 requested. The renderer requests 60/90/120 Hz output
when timing is supported. Actual 3x/4x requires fresh compatible refresh,
at least eight GPU timing samples, conservative GPU headroom and 30
consecutive eligible admissions. Downgrade immediately when these fail.
At most three intermediate images precede the current real image. All
phases use the same real-frame pair and flow; none uses synthesized history.
No extra flow search per phase. If an extra allocation or resolve fails,
re-render a single midpoint at 0.5, otherwise fall back to real only.
Extra full-size images are lazily allocated and retired with existing
queue lifetime handling. HUD is composed from the current real HUD.
The resolve timing includes HUD for multi-phase work; there is no separate
HUD timing sample in that path. A single phase retains separate timings.

The existing scheduler handles sequential targets per group. Extra phases
are optional, and failed/late acquisitions do not block the real job.
Timing extension requests are not actual scanout measurements.
3x/4x are experimental, not guaranteed FPS, and may remain at 2x.
Device tests should compare GPU cost, visible cadence, battery, thermals,
latency and memory on 60/90/120 Hz modes. The 30 FPS simulation cap is unchanged.

# DSR Native Enhanced — Performance engineering roadmap

## Wave 1: low-risk CPU and frame pacing
- Make sleep-site profiling opt-in; existing explicit profile=1 remains respected. Set profile=0 in settings for representative benchmarks.
- Replace pipeline compile completion polling with per-job condition variables; preserve the 2.5 ms budget and the mandatory one-shot wait.
- Avoid initializing texture workers for single jobs and wake only as many helpers as needed for small batches.
- Reduce FPS overlay text updates and guard zero-duration percentile samples.

## Wave 2: measure and prioritize
Use the existing detailed FPS overlay and opt-in CPU profiler. Record identical camera route, map, resolution, refresh, graphics options, power mode, temperature, online/offline and shader cache state. Test cold and warm cache independently, repeat at least three times. Compare median frame time, p95/p99, 1% low, CPU/GPU time, RSS, upload bytes, pipeline waits, submissions and thermal status. A 60 FPS budget is 16.67 ms. Avoid equating intentional pacing waits with CPU bottlenecks.
- CPU: profile guest sleep/futex/clock overhead, command decoding, draw preparation, descriptor hashing, texture conversion, geometry prehash. Evaluate PGO and ThinLTO in isolated builds; no fast-math globally, no forced thermal/clock changes. Use the OS scheduler; compare affinity modes.
- GPU: compare Xclipse system driver, present modes, barriers, render pass counts, bandwidth and GPU timestamps. Keep depth/stencil and visibility correctness. Do not enable async skipping, FP16, or relaxed barriers blindly. Cache/prewarm observed pipelines and validate driver cache identity. Optimize enhanced bloom/composite and exposure with pixel comparisons; preserve HUD, fog and particles.
- Memory: measure stream flush frequency, staging buffers, geometry eviction, texture cache hit rate, allocation pressure; tune sizes by device memory tier. Reuse scratch storage; validate fence ownership and resource lifetimes. No unbounded caches.
- Multiplayer: measure JNI/network and world-registry costs at idle, host-only and with peers. Use versioned delta/state coalescing for unchanged snapshots where protocol allows; never drop one-shot events or change authority. Keep offline hooks dormant where possible. Do not touch warp, combat, mimic animation semantics or world authority without targeted regression tests.
- Android: inspect touch/compositor overlay cost, logcat/file I/O, GC, activity lifecycle and sustained thermal behavior; reduce debug output when not requested. Evaluate ADPF hints using actual thread IDs and measured work, with API/runtime fallback.

## Acceptance
Compare identical routes in Asylum, Burg and a particle-heavy scene; validate menus, textures, lighting, fog, HUD, camera transitions, saves, audio, 30/60 FPS and existing multiplayer flows. Test at least 15 minutes sustained on Galaxy A56 and a second GPU family if available. Reject visual defects, lost events, crashes, increased memory pressure or worse p99. Build success is not a device benchmark. No claimed FPS gains without measurements.

## Wave 2 implementation — CPU hot paths
- Exact 64-bit conversions for normal time values, wide fallback for extreme values.
- Reuse clock tick in offline polling; refresh after existing sleep only.
- Nonblocking event/semaphore probes avoid reading the clock; preserve locking and auto-clear/permit semantics.
- Global epoch wake skips kernel syscall when no registered waiter; SC registration and expected-value check prevent lost wake.
- Affinity watchdog honors backoff before querying the kernel; no clock/thermal overrides.
- Optional compiler comparison: gradle assembleDebug -PdsrIpo=true. Default off pending ABI/TLS, APK and device benchmarks. PGO deferred until representative profiles are available.
- Standalone timing and wake protocol tests run before APK build. Compare CPU/GPU-bound scenes independently; no measured FPS gain yet.

## Wave 3 implementation — Vulkan command overhead
- Batch adjacent changed vertex bindings; preserve gaps, untouched bindings, draw order, index and instance state.
- Combine identical front/back stencil updates into a single command only when both need updating.
- Replace per-pass dynamically allocated framebuffer keys with fixed exact keys (render pass, size, attachment count and all views), including postprocessing; discard redundant newly created framebuffer on concurrent cache insertion.
- Bound submission handoff spin and block on a condition variable for slow recorder/driver work. GPU fence and resource-reuse rules are unchanged.
- Skip zero-length draw-packet copies. No shader precision, depth, barrier, render-pass compatibility, asynchronous pipeline policy or resolution changes.
- Exhaustive 16-binding masks and framebuffer-key regression tests run in CI. Benchmark command counts, CPU render/recorder time, p95/p99 and GPU time on Xclipse and Adreno before more invasive pass/barrier tuning.

## Wave 4 implementation — streaming and memory
- Copy uniforms then zero only alignment padding, preserving exact bytes and exposure modifications.
- Converted texture RAM cache uses O(1) LRU instead of FIFO, same 96 MiB payload limit; verified disk hits promote from ordinary memory to avoid repeated storage reads. No cache format or texture quality change.
- Count active background conversion against the three-job limit (24 MiB maximum payload per job); drop completed work when renderer is shutting down.
- Copy-worker completion uses bounded spin followed by condition variable; maintain original completion sequence before GPU submissions and guest writes. Recycle at most eight idle copy batches.
- Disk cache writer reuses batch metadata buffers, releases payloads when idle, fixes reservation accounting if a write fails while a producer copies.
- Test LRU, byte bounds, padding, disk roundtrip/promotion in CI. Profile cold/warm streaming, RSS, page faults and frame-time percentiles; no measured FPS gains yet. GPU heap suballocation and dynamic cache budget tuning deferred pending measurements.

## Wave 5 — frame stability and no-quality-loss reductions
- EASU and RCAS exact reciprocals now handle zero gradients and black/white limiters without NaNs. EASU coordinates explicitly retain high precision; no tap or quality preset removed.
- On the verified 1.0.0 tone-map path, FXAA/FSR cannot promote a world intermediate solely on the HUD heuristic before the final tone map, even when Enhanced post FX is off. Unknown builds retain existing behavior. Validate fog gates and bonfire transitions with AA only, FSR only, both and neither.
- At native output size, standalone FXAA can write directly to its destination when no later sharpening or grading is requested. A successful EASU result survives RCAS pipeline failure.
- GPU per-pass profiling is opt-in through profile=1; explicit render traces still capture timestamps. Vesper diagnostic reports keep their cadence and atomic rename, while file writes use a bounded latest-snapshot worker. Live graphics settings skip locking when idle; compact FPS overlay avoids identical redraws.
- Multiplayer, visual presets, render scale, texture and shadow quality, frame generation settings and Enhanced effect shader algorithms are unchanged. No FPS or artifact-fix claim until Android validation. Test cold/warm cache, native and scaled output, both FSR precisions, AA modes and sustained p95/p99.

- Wave 5 follow-up: walk active texture and shadow bitmasks rather than scanning 32 slots per shader stage, preserving binding order and semantics. Only query tone-boundary version after the exact draw signature matches. Log post-pipeline compilation taking at least 8 ms to separate first-use compilation stalls from steady-state GPU cost. CI verifies latest-snapshot file writer behavior and atomic rename. Pipeline prewarming remains pending actual format/timing evidence.

## Wave 6 — G720 system-driver dark-scene compatibility
- Preserve native light shafts on supported builds: no equivalent Enhanced replacement exists. Requested AO/DOF keep the native path until the replacement has passed preflight and is armed; disabled effects remain disabled in Reforged mode. Unsupported boundaries and recovery keep requested native effects.
- On Mali-G720 using the system loader only, retain reference PCF shadow filtering (same maps, compare and resolution), keep native bloom when selected rather than blacking out its chain, suppress duplicate Enhanced bloom, and protect the Filmic shadow toe without increasing exposure or raising black. Other GPUs and custom drivers keep existing shadow/bloom paths. Invalid depth and AO samples are neutral rather than poisoning output. FSR-only world tracking recognizes the final tone-map boundary.
- Conservative compatibility patch, not a confirmed device root cause. Compare reported scene on identical game build, camera, settings and system driver, plus 45/60 FPS timings. Validate AO/DOF handover, shafts, bloom toggles, HUD and FSR. No multiplayer changes.

## Wave 7 — UI stalls and allocation recovery
- Serialize current multiplayer state only after the network worker takes the latest queued snapshot. The main thread retains the exact room, member, sequence, age and immutable state at sample time; the existing JSON and packed network formats stay unchanged. Verify host and client snapshots, recovery after reconnect, same-map and cross-map joins, and old-state coalescing.
- Reuse and completely clear the native submission frame at 18 Hz. The JNI entry copies the frame synchronously to its stack before returning; no native references to the Java array survive a tick.
- Aggregate 10 seconds of multiplayer UI tick timing (sample, state preparation, world sync, maximum total, maximum scheduling delay). Log only a window with a tick of at least 10 ms. Use these numbers to choose the next JNI/world-sync changes; a successful build alone does not establish a timing win.
- Read detailed-overlay resident memory on a worker instead of the UI thread. The compact FPS overlay remains unchanged.
- Query Android thermal headroom off the UI thread every 15 seconds and apply the existing hysteresis on the UI thread, ignoring results from paused or replaced sessions.
- If the optional Vulkan geometry cache runs out of memory, retry smaller allocations down to 32 MiB instead of disabling caching for the run. Preserve the cache's existing fence/segment rules. Release a failed stream buffer and descriptor pool before giving up; include Vulkan failure codes in the log. Driver and game correctness still require device tests.

### Device gates for the remaining proposals
Record three identical cold and warm routes on the Galaxy A56 and a second GPU family, with detailed FPS and a native render capture on one representative slow frame. Capture the 10-second P2P timing lines for offline, an empty hosted room, and a room with peers. Compare CPU/GPU p95/p99, RSS and thermal headroom over 15–20 minutes. Make separate changes for pipeline prewarming, dynamic staging/geometry budgets, render pass fusion, world-delta sampling, and compiler options only when their corresponding measured bottleneck is present; compare image output and multiplayer authority before enabling each change.

## Wave 8 — world catalog sampling allocations
- Preserve all five identity fields for object duplicate detection, but use a reusable exact-key table instead of building one string per object at every 120 ms sample. A hash collision probes and compares the complete tuple, so it never treats distinct objects as the same. Compare randomized 512-object catalogs against the prior string-key behavior in CI.
- Keep the fresh JNI sample as the local snapshot; only copy when freezing a peer transfer. Do not change the sampling interval, world authority, event delivery, object count or registry protocol. Measure allocation and UI-tick p95/p99 during active co-op before making further world-sync changes.

## Wave 9 — native Android performance hints
- The manifest already sets appCategory=game and isGame=true. Keep OEM interventions available; read the selected Game Mode on resume without claiming app-side mode support.
- Load optional Android native ADPF symbols at runtime (API 33+); use the actual game render thread and its current FPS period. Report elapsed work before intentional pacing sleep; ignore movie, first-frame, paused and >250 ms discontinuity samples. Update target only when it changes; close on native pause. Unsupported devices retain normal pacing. Do not force CPU frequencies or disable thermal protections.
- Android 31–32 Java hint fallback, Game State integration, UI presets, dynamic effect quality, deeper Vulkan and network changes remain pending targeted validation. Verify ADPF log on supported hardware, compare p95/p99 and thermal headroom with equivalent settings; no guaranteed FPS increase.

## Wave 10 — compatibility and memory pressure
- Fix minSdk 29 compilation of the optional ADPF symbols by declaring their documented function pointer signatures explicitly (no direct references to API 33 declarations). No hard link to new symbols.
- Android trim and native low-memory notifications request a renderer-owned LRU limit of 24 MiB for converted CPU texture levels; recover to 48 and 96 MiB in 90-second steps without new pressure. No live GPU resource eviction or texture quality changes. CI tests capacity shrink, recent-entry preservation, zero and recovery.
- Encode immutable multiplayer word arrays directly into the same little-endian bytes, removing temporary ByteBuffer wrappers without changing protocol, sequence or authority.
- Verify on Android; adaptive quality, GPU pass fusion, thread scheduling changes and deeper network deltas remain experimental until measured and tested.

## Wave 11 — depth shader and diagnostic overhead
- AO prepare skips native-disabled AO before depth-neighbor sampling. Composite shares the signed CoC computed in main and skips AO reconstruction when its result will not be applied. Preserve taps, weights, precision, quality and enabled effect selection; compare output on real GPUs.
- Detailed FPS overlay computes exact slowest 1% from the three largest intervals instead of allocating and sorting a copy of the bounded 240-entry ring; fallback to exact sorting if history grows. Starting a benchmark clears stale previous results.
- Android Game State API 33+ reports only verified native module startup/loading, clears on completion, failure or pause; no guess about in-game menu or loading states. API 29 remains supported.
- Full Adaptive Performance Engine, custom presets, GPU-specific performance tuning beyond current feature gates, advanced pass fusion and protocol-level deltas are not completed by these changes. Require on-device captures and regression tests.

## Wave 12 — adaptive samples and network serialization
- Do not train dynamic FPS with disabled-limiter, movie or >250 ms discontinuities. Expire GPU timings after 500 ms and restart smoothing when fresh samples return. Invalid/nonfinite GPU samples are rejected. CI covers sample boundaries. Existing fixed FPS, thermal caps, resolution options and gameplay time-step policy remain unchanged.
- ADPF unsupported/unavailable fast path avoids acquiring a mutex every frame; retry transient session failures on resume, never force clocks.
- Pass immutable worker-owned pose JSON directly into the existing packed codec instead of re-parsing the UTF-8 representation. Retain JSON size validation, wire layout, Base64 payload, fallback and snapshot coalescing. Allocate packed scratch by upper-bound row count instead of 8 KiB every call. Device round-trip and network benchmark still required.

## Wave 13 — renderer housekeeping
- Reuse dirty-texture notification scratch capacity across command lists. Preserve every notification, original order, locking and reupload policy; discard oversized idle scratch (>4096 entries).
- Cache raw physical-device format properties for repeated ASTC fallback and Enhanced auxiliary image queries. Existing BC overrides, texture selection, feature requirements and driver fallback remain intact; clear the new cache on driver fallback.
- Avoid constructing a pipeline-cache path when its revision is unchanged or a write is active. The existing writer runs with ordinary CPU affinity and best-effort lower priority; no cache format or synchronization change. Android measurement and visual regression tests remain required.

## Wave 14 — Android Game Mode and thermal-aware automatic FPS
- Read Game Mode after JNI registration and on resume/focus. Battery mode caps only explicitly automatic FPS at 30; manual and unlocked FPS, movies, and frame generation keep existing behavior. Unknown and older Android versions retain current policy. No OEM opt-out or forced clocks.
- Dynamic FPS uses its actual thermal/Game Mode ceiling when evaluating workload, clears stale streaks when effective FPS changes, and does not climb to a rate forbidden by that ceiling. Existing thermal caps and graphics preferences remain intact. CI tests the ceiling policy. Device tests remain required.

## Wave 15 — pipeline persistence and adaptive hysteresis
- Increment pipeline-cache revisions when a successful graphics pipeline completes, before publishing its completion, rather than when requests are queued. A background compile finishing after a snapshot now leaves the cache dirty for the next save. Existing device UUID checks and Vulkan synchronization remain unchanged.
- Preserve adaptive FPS recovery holds across ordinary rate transitions; reset only measurement streaks on external ceiling changes. Skip downgrade candidates which would leave effective FPS unchanged under a thermal or battery cap. CI covers effective-rate selection. No new speculative pipeline or draw skipping policy.

## Wave 16 — Android 12 hint compatibility and verified online Game State
- Keep manifest game classification and OEM Game Mode interventions intact. Do not declare app-owned Game Mode support until equivalent quality and battery behavior is validated; Android 12 OEM Game Mode availability varies by device.
- When Android 31+ has no native hint symbols, use Java PerformanceHintManager on a dedicated host JNI worker, not the guest render thread. Forward the actual render TID, measured work and target frame duration through a bounded latest-sample slot; discard stale samples. Close on native pause and shutdown; retry failed Java sessions after reset. Native ADPF remains preferred on API 33+; unsupported services are optional.
- Report uninterruptible Game State only during foreground, verified local gameplay with connected peers and a submitted native bridge frame. Clear on bridge reset/pause, allow 500 ms of missing samples, and preserve verified startup loading. Offline/title/in-game loading remains unknown until trustworthy native signals exist.
- Device acceptance: Android 12/12L (Java fallback), Android 13+ (native ADPF), Android 10/11 (no hints), unsupported service, resume, 30/60 FPS changes and online entry/exit. Check classification and logcat; compare frame times and thermal headroom. No claimed FPS gain before device testing.

## Wave 17 — native transition observation, Game State, ADPF group and RAM budget
- Exact Switch 1.0.0 frame hook samples existing event gate and validated local actor at 10 Hz even offline. Require positive warp/loader signals for transition; pending alone, missing actor, unsupported builds and expired samples are unknown. This reports native world transitions, not a proven visual loading-screen detector. 1.0.3 keeps startup-only loading until mapped. No new guest writes or multiplayer behavior changes.
- Foreground Android polls state at 250 ms, rechecks Game Mode and available/threshold/total RAM at 10 s cadence, memory query on the existing worker; stops on pause. Report observed gameplay/transition using Game State API 33+. Preserve OEM interventions and manual settings.
- During observed transitions, reject adaptive/ADPF frame samples and defer optional pipeline cache snapshots; keep revisions dirty. No forced clock, frame-rate, rendering, save or network changes.
- Native ADPF groups actual recorder and copy worker IDs with render thread (shared frame deadline), recreates on membership change, retries single-thread session on vendor rejection. Java fallback still single-thread. Benchmark group benefit and CPU/thermal cost before expanding to other workers.
- Converted CPU texture LRU budget 24/48/96 MiB follows RAM headroom and low-memory callbacks; shrink promptly on render owner, recover in 90 s steps outside transition. No GPU live-resource eviction, geometry resizing or disk-cache changes. Pure policy cases added to CPU CI tests. Physical validation remains necessary.

## Wave 18 — loader evidence, ADPF Java group, cache allocation ceilings
- Reuse the existing exact-build native placement callback as short positive transition evidence, independently of multiplayer ownership. The read-only world observer holds uncertain evidence briefly and requires two stable gameplay samples to end a transition; freshness remains bounded. This is not a validated screen-pixel detector; 1.0.3 has no verified internal loader mapping.
- Suspend ADPF on transition entry, exclude the first post-transition timing sample, and preserve adaptive FPS recovery hold while clearing stale measurements. Java fallback now uses the same real render/recorder/copy thread group as native ADPF, retrying single-thread on vendor rejection. No hints for fabricated work or independent shader compiler tasks.
- Android low-memory callback joins the existing trim path. Geometry allocation respects RAM tier (64/128 MiB upper bounds in pressure tiers, otherwise user maximum) and Vulkan budget; validate the queried memory type and heap. Existing allocated GPU buffers are never resized in flight. Parked GPU-drawn images can contain irreplaceable pixels and must not be evicted under a generic cache policy. Full live geometry migration remains unimplemented pending fence and workload validation.
- Add tests of transition hysteresis and allocation ceilings. Game State transitions are logged once per change. Device testing still required.

## Anti-stutter and Android integration
- Speculative geometry hashes are limited to 512 jobs, 2 MiB per list, max 512 KiB per range. If workers are still active the next list clears their lookup and falls back to synchronous validation without spinning or replacing their storage. Workers enroll under the publication mutex. No quality changes.
- ADPF NDK and Java calls run on the existing bounded host worker (latest sample only, try-lock submission); no service calls on the game frame thread. Native thread IDs are captured at submission.
- Frame pacing rebases on FPS/refresh changes and transitions; skip mailbox sleeps for display-timed/generated presentations.
- Manifest retains game category and explicitly preserves OEM Game Mode interventions; state is republished on resume. Supported devices can use sustained performance in standard/battery modes during the active native session; peak performance/custom modes retain OEM behavior. No privileged API or thermal bypass. Sustained mode may trade peak FPS for stability. No device measurements yet.

Follow-up: refresh-mode rebasing tolerates small measured-period jitter (5% or 0.25 ms); prehash discovery scans at most 2048 candidates and cannot reuse speculative hashes after guest writes. Sustained-mode capability is cached per Activity to avoid repeated service lookups on unsupported devices.

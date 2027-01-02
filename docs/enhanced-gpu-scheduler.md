# Enhanced GPU Scheduler

## Scope

Enhanced GPU Scheduler is the host-side admission controller for the NVN
render-thread queue. It prevents the producer from building an unbounded
backlog when command-list execution falls behind. It complements the Enhanced
Performance Engine (EPE): EPE selects a pressure tier, and this adapter applies
the corresponding queue-depth ceiling.

This is not a replacement for Vulkan's hardware scheduler and does not reorder
commands inside a command list or across submissions.

## Queue behavior

Each accepted NVN command-list submission remains a distinct FIFO task. The
queue counts both tasks waiting to execute and the single task currently being
executed. When the outstanding count reaches the current ceiling, the producer
thread waits on a condition variable until the render thread completes work and
capacity becomes available.

| EPE tier | Outstanding task ceiling |
|---|---:|
| Normal | 96 |
| Elevated | 64 |
| High | 32 |
| Critical | 16 |

The values are conservative starting limits, not measured device-specific
optima. Critical pressure retains a non-zero queue so required rendering can
continue to make progress.

## Correctness guarantees

- Submitted command lists are never dropped.
- Original submission order is preserved.
- Fence/sync targets continue to refer to the sequence returned for each task.
- No additional Vulkan device-idle wait is introduced.
- The scheduler does not alter draws, uploads, copies, or command contents.
- On synchronous host/test backends, execution remains inline as before; the
  queue-depth limit does not add blocking there.

Backpressure can make the game's submitting thread wait when the render thread
is persistently behind. This is intentional: it bounds queued work and latency
instead of allowing pending host tasks to grow without limit. The wait should
be visible in telemetry and must be compared against frame-time improvements;
it is not inherently a performance win.

## Runtime diagnostics

The Vulkan backend reports every ten seconds:

- Current outstanding tasks and configured limit.
- High-water outstanding task count since process start.
- Number of submissions that encountered backpressure.
- Cumulative producer wait time caused by backpressure.

These values are needed to tune the initial ceilings on representative Android
devices. A low queue depth alone does not prove higher FPS or smoother frame
times.

## Validation

1. Run the Enhanced Performance Engine host tests and the full runtime test
   suite.
2. Verify FIFO execution and NVN sync behavior with multiple command lists.
3. Profile identical camera paths at each EPE tier on Adreno, Mali, and Xclipse.
4. Compare p50/p95/p99 frame time, queue high-water, backpressure events/time,
   render-thread duration, GPU time, memory use, and thermals.
5. Check that sustained backpressure does not create visible stalls or a new
   frame-pacing regression. Retune limits only from measured traces.

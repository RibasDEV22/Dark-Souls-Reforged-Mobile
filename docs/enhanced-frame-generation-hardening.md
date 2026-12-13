# EFG production hardening
Review of seven modules: fail closed for recorder-side temporal descriptor
allocation failures using an atomic generation checked by queued synthetic
presents; reset history at the next real-frame boundary. Do not queue-present
on failed vkQueueSubmit (unsignaled semaphore); mark the swapchain dirty.
Memory pressure retires all EFG buffers through deferred retirement and
blocks reallocation for two seconds. Disable retires history, clean color,
midpoint, HUD and scratch images. World transitions invalidate history.
Depth assist requires exact extent and restores prior guest layout.
Repeated multi-phase deadline/acquire drops inhibit 3x/4x for 90 observations.
Sparse timestamps accumulate independent cost hysteresis; reject invalid
stage timings. Shared temporal recorder faults conservatively invalidate EFG.
Host regression tests cover recovery and sparse timing. Physical device
validation and measured speedup are not claimed.

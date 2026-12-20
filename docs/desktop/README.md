# DSRM Desktop — Foundation I

This is the first Windows x86-64 target of the existing repository, not a new
emulator or a port of the original PC executable. No Android emulator or game
data is included. Use the source in this repository as the single source of
truth for Mobile and Desktop.

## Current implementation

- Native Windows executable with Win32 Vulkan WSI and system GPU driver. The
  same surface adapter is used by the Android renderer.
- Win64 virtual memory implementation used by the shared NSO loader,
  relocation, module protection and thunk allocation. The guest image is
  mapped but never executed on x64.
- Shared thunk registry exposes exact guest entry PC, host target, import index
  or callback data on non-AArch64 hosts. Direct ARM64 mobile execution has no
  per-call registry overhead.
- Native Windows GPU enumeration and combined graphics/present queue
  selection. Discrete GPUs are preferred; native BC texture support is
  reported instead of applying Adreno-specific driver patches.
- The existing shader build is now a common CMake function, producing the
  same Enhanced shader pack from the same files on both platforms.
- Separate Windows-only workflow, manual dispatch, Release x64, native
  executable and generated shaders. No tests or Android build in this job.

**This is not a playable build**. The ARM64 execution backend, callback ABI,
full NVN backend and platform services must be integrated before producing an
actual playable Windows package. In particular, it is incorrect to treat
CanExecuteGuest() reporting false as a successful game launch.

## Build

Dispatch **Desktop Build (Windows x64)** in Actions after enabling the
workflow for the desired branch. Download the desktop foundation artifact.

From an MSYS2 CLANG64 shell with clang, cmake, ninja, Vulkan headers and
shaderc installed:

```sh
cmake -S . -B build-desktop -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++
cmake --build build-desktop --target dsrm_desktop --parallel 4
cmake --install build-desktop --prefix dist-desktop
```

The executable reports the detected Vulkan device and surface compatibility.
The optional `--inspect <game_dir>` argument maps a local extracted
`exefs/main` through the existing NSO loader. It does not launch the game,
change saves, or bind the guest's functions to executable x64 callbacks.

## Runtime integration contract for the next patch

1. Integrate an AArch64 translator (e.g. Dynarmic, subject to compatibility
   and license review) with one guest register context per thread and shared
   host mappings for NSO, heap and buffers. Resolve guest-to-host transitions
   before the translator decodes the emitted import/veneer bytes using
   FindGuestThunk(). Preserve
   guest x0-x8, x16, x30, v0-v7, SP, LR and flags; keep support for callbacks,
   scalar/FP/aggregate returns and reentrancy. Native AAPCS64 is not the Win64
   ABI, and merely switching CanExecuteGuest() on would be incorrect.
2. Route HLE_FUNC, HLE_ALIAS, dynamic NVN thunks and runtime hook callbacks
   through typed call bridges; handle data imports, TLS, setjmp/longjmp,
   guest thread entry and invalidation when instructions are patched. Keep
   Android native entry paths intact and all hook offsets image-relative.
3. Finish compiling the shared NVN backend on Windows: remove the Android-only
   compilation guard only once platform-specific calls (Choreographer,
   affinity/priority, user-file I/O, self-memory reads, statistics and
   AdrenoTools) are adapted. Retain all shared effects and GPU feature gates.
   Do not duplicate vk_backend.cpp or use a second graphics pipeline.
4. Port heap/write watch, thread synchronization, file system, input,
   lifecycle, crash diagnostics, audio output/voice and Nexus networking
   using Win32/standard C++ implementations for host calls. Keep the
   existing multiplayer protocol, parser and gameplay/session policies.
5. Replace the foundation entry point with the event loop and runtime boot
   once the execution path is actually implemented. Do not expose a dry-run
   as a successful launch. Preserve independent Android/Desktop workflow,
   game-file paths and personal saves.

## Verification

Foundation I was committed without running compilation or tests by request.
The desktop pipeline is manual; hardware/driver compatibility, ARM64 execution
and Android regression checks must be validated later.

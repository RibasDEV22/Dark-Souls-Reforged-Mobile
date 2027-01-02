# DSRM Desktop — Windows x64 development runtime

## Current status — 2026-12-20

The Windows target now has a development boot path and native launcher linked
to the same core, Vulkan backend, generated shaders and public HLE modules as
Android. It is **not a verified playable release**. The desktop CI run 50650514978 advanced past the previous Dynarmic/mcl
integer-sequence failure but stopped compiling reg_alloc.cpp because the
pinned fmt ostream header depended on private libc++ header __std_stream.
The Windows CMake configuration removes that optional private console path
in favor of public ostream writes. CI run 50651895447 passed that blocker
and reached the native core, where the SDK did not expose two Interlocked
aliases. Scalar compare-and-swap now uses compiler atomics and aligned
128-bit compare-and-swap uses CMPXCHG16B, without a libatomic dependency.
The latest fix awaits compilation; no new test suite or workflow dispatch
was performed in this patch.

### Build and start

The **Desktop Build (Windows x64)** workflow remains independent and manually
dispatched. Its artifact contains `DSRM-Desktop.exe`, the generated shaders,
dependency license and this guide, not game data. Install current Windows
drivers for a Vulkan-capable GPU; the runtime checks for Vulkan 1.1+ and a
combined graphics/presentation queue. AMD driver and actual hardware
compatibility still require validation.

For a local build, use the MSYS2 CLANG64 environment with clang, CMake, Ninja,
Vulkan headers, shaderc, Boost and winpthreads (see the desktop workflow for
the precise dependency names). The workflow is the authoritative build and
packaging recipe.

Double-click `DSRM-Desktop.exe`, select your own local game directory
containing `exefs/main`, configure Graphics or Controls, and choose Play.
The development program also provides `--gpu`, `--inspect <game_dir>` and
`--run <game_dir>` for GPU information, non-executing import inspection
and development boot respectively.

Settings, caches and saves are separate from Android under
`%LOCALAPPDATA%\DSRM\desktop`. Only one process can lock that data directory
at a time. Directory traversal, temporary save snapshots and cache writes
use Windows-native UTF-16 filesystem boundaries. Do not move valuable saves
into this development runtime before validating save/load; no migration
is attempted.

### Keyboard and mouse

| Input | Action |
| --- | --- |
| WASD / Alt | Move / walk |
| Mouse | Relative camera |
| Space / hold Space | Dodge / sprint |
| LMB / Shift+LMB | Light / strong attack |
| RMB / Shift or Ctrl+RMB | Guard / left-hand skill |
| Q / middle click | Lock on |
| E / R / F | Interact / use item / change grip |
| Arrows / C / G | Equipment / left stick click / gestures |
| Esc; Enter or E; Backspace or Space | Game menu; confirm; back |
| F1 | Quick launcher |
| F2 | Graphics |
| F3 | FPS title |
| F4 | Controls and sensitivity |
| F5 / F6 | Save / log folder |
| F7 | Global directory (read-only) |
| F10 | Release or capture mouse |
| F11 | Borderless fullscreen |
| Alt+F4 | Native close confirmation |

XInput is supported, and Windows creates no mobile touch buttons. Raw Input
uses the shared relative-camera path when available; a confined cursor
fallback is available if Raw Input registration fails. Loss of focus or
native dialogs clears inputs and releases capture. Clicking while F10 has
freed the cursor does not trigger attacks. Native text requests and title
notices remain pending across launcher/lobby modal loops; the text field
honors the guest UTF-16 length and the native dialogs support default
buttons and keyboard navigation. In-game button remapping and
native menu detection must still be validated.

### Graphics and audio

The launcher persists shared Enhanced Rendering settings, divided into
post-processing, materials/shadows, reconstruction, presentation and
performance categories. The common live-setting queue is used for supported
changes; no independent PC renderer or shader pack is maintained.
Windowed output sizes are 960x540, 1280x720, 1600x900 and 1920x1080,
fitted to available monitor space. The render HWND is per-monitor DPI-aware
(on supported Windows versions); native launcher/text/lobby dialogs use
Windows GDI scaling, and the folder picker uses the modern Unicode shell
dialog when available. These are presentation sizes, not
a claim of native 1080p guest rendering. Internal resolution (50/75/100%
of 720p), HUD/effects target (720/900/1080), shadow maps, background
pipeline compilation and 30/60 FPS cap apply at the next launch.
Experimental reconstruction, water and frame generation retain their
existing implementation and hardware/scene gates.

The audio adapter uses WinMM PCM with bounded device recovery and
the shared PCM processing path. Local movie decoding uses Media Foundation,
with per-thread COM initialization, serialized reader calls and bounded
guest packet buffers. Unsupported formats remain unsupported. Windows N
may require the Media Feature Pack.

### Multiplayer

The launcher and F7 can query the existing global lobby through native
WinHTTP WebSocket/TLS. The directory shows room entries and presence using
a distinct desktop build ID. It does **not** join or host games, exchange
gameplay state, activate developer access, bypass version/identity checks,
or advertise text/voice capability. Full desktop multiplayer still requires
an authorized Windows Nexus SDK/transport, the gameplay/session bridge and
its identity, grant and lease validation. The Android client and its
existing networking remain in place.

### Validation still required

- Compile and package the Windows executable with the manual desktop workflow.
- Verify boot, real gameplay, unsupported imports/instructions and integrity
  of C++ stream/locale and guest TLS/aggregate/variadic ABI cases. Binary128
  add/multiply/compare/conversion and nested guest FP state now have explicit
  adapters. The registered swprintf import now writes bounded UTF-32 guest
  strings, with UTF-8 narrow input, character-counted width/precision and
  LP64 numeric arguments. Unsupported format conversions (including
  binary128 printf, positional arguments and printf %n) still report an
  explicit error. Desktop fgetws now decodes UTF-8 file data into bounded
  UTF-32 guest buffers using the same decoder, while fread validates buffer
  extent and rejects count overflow. Other guest locale encodings and full
  stream ABI semantics remain unverified; this is not full emulation/ABI verification.
- Validate AMD/other Windows Vulkan drivers, resizing, controls and performance,
  media formats, audio device changes, input contexts and save/load.
- Validate Android regressions once the shared changes can be checked.
- Full multiplayer/session transport and cooperative runtime shutdown are not
  implemented here. Exiting a running guest still uses an explicit
  immediate-close confirmation; save in-game first.

The geometry write-watch and checked owned-memory store changes are
source-level improvements, not measured performance gains. The historical
foundation notes below describe the state at their respective commits,
not current release readiness.

---

# Historical foundation notes — Foundation I & II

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

## Foundation II — translator and shared runtime adapters

This patch adds a Dynarmic AArch64 translator at pinned upstream revision
`a41c380246d3d9f9874f0f792d234dc0cc17c180` (0BSD). The native Windows build
links it and compiles the shared NVN renderer, recorder, shader translator,
game PCM processing and native input/audio adapters into a separate runtime
archive. The archived upstream revision is reproducible, not a representation
of the latest Dynarmic development.

Implemented in source:

- Per-thread guest execution contexts, bounded owned VM mappings, register
  frames, exclusive monitor, code-cache epoch invalidation, thunk interception,
  scalar/float typed HLE bridges and guest setjmp/longjmp within a guest frame.
- AAPCS64 scalar stack argument decoding, typed NVN registration and typed
  runtime hook registration without duplicating the existing game logic.
- Win64 reserve/commit/discard for the shared guest heap and WaitOnAddress
  integration for existing synchronization primitives.
- Same Vulkan backend with native GPU selection, Win32 resize handling, DWM
  timing samples, native cache/file helpers and driver-specific Android guards.
- WinMM PCM output with bounded ring; the existing audio restoration remains
  shared. Win32 keyboard, Raw Input mouse, XInput gamepad mapping into PadState.
- Manual desktop workflow obtains the pinned translator dependency and builds
  only the Windows targets, without running tests.

**Not yet a playable build:** the developer executable remains an inspection
front end; the runtime-parts archive is compiled separately and isn't linked
into the executable. Full host service integration, HLE data mappings/TLS,
varargs and aggregate ABI handling, interpreter fallback, write-watch,
guest thread/lifecycle setup, filesystem, cutscene/audio-input, Nexus transport,
UI/settings and runtime launch remain necessary. Instruction cache epochs are
observed at a slice boundary; concurrent live code patching needs coordinated
quiescence before it is safe. The conservative checked memory callbacks are a
correctness-first base, not a benchmarked fast-memory solution. The existing
runtime's CanExecuteGuest() remains false on x64 deliberately until the game
can boot through its HLE flow. No game data or proprietary game assets are
included.

No build, gameplay run, smoke test, or regression suite was executed during
this patch, as requested. The workflow has not been dispatched.


## Foundation III — development game boot

The Desktop executable is now linked against the shared core as an OBJECT
library. This is important: all HLE/NVN registrations must be retained by the
linker, including files referenced only through static constructors. The
inspection-only executable name is replaced by `DSRM-Desktop.exe`.

Once a successful Windows build is available, use a command prompt:

```powershell
.\DSRM-Desktop.exe --inspect "D:\Games\DSRM"
.\DSRM-Desktop.exe --gpu
.\DSRM-Desktop.exe --run "D:\Games\DSRM"
```

The directory must contain the user's own local game files in the layout the
shared runtime expects, including exefs/main. No game data is bundled.
`--run` is a **development boot path**, not a verified playable release.
The default cap is 30 FPS to minimize assumptions at boot; the original
shared renderer, frame pacing, shader generation, and HLE logic remain in
use. Win32 handles the window, keyboard/XInput, mouse, text input, GPU probe,
and the existing configuration state. Personal saves, temporary saves,
caches and logs are separated under `%LOCALAPPDATA%\DSRM\desktop`.
Do not copy personal saves into this development environment until save
handling has been validated; no save migration is attempted automatically.

This patch adds native positioned 64-bit file I/O, shared data import
visibility, guest TLS storage and stack bounds, native wait/wake,
geometry write tracking, typed libc imports and selected Win64-specific
LP64/wchar/time and printf/va_list adapters. A separate guest libc++ string
representation and x8 indirect-result adapters avoid interpreting those
objects as Win64 layouts. The Windows diagnostic implementation reports
thread CPU time and blocked spans rather than claiming instruction sampling.

Remaining gaps: the interpreter fallback, full guest TLS semantics,
all remaining aggregate/variadic/iostream/locale cases, real desktop movie
decoding, Nexus networking/voice, settings/UI parity, cooperative shutdown,
and performance/AMD driver validation. Some host objects have not yet been
converted to explicit guest-visible resources. The boot path stops on
unsupported imports instead of claiming they work. The renderer and game
threads still require a real device run. The CLI currently uses defaults
instead of reading every Android settings option. Closing a live guest
requires explicit confirmation and terminates the process; save progress
in-game first. No builds, boot attempts, or automated tests were run in
this session.


## Foundation IV — native launcher and keyboard/mouse

Double-click `DSRM-Desktop.exe` to open the Windows launcher and select a
local game directory. The executable remembers it and its desktop settings
in `%LOCALAPPDATA%\DSRM\desktop\desktop.ini`. The CLI inspection and boot
options remain available. Default presentation cap is now 60 FPS, with
30 FPS selectable for the next launch.

| Input | Action |
| --- | --- |
| WASD / Alt | Move / walk |
| Mouse | Relative camera input |
| Space (hold to run) | Dodge / run |
| E, R, F | Interact, use item, switch grip |
| LMB / Shift + LMB | Light / strong attack |
| RMB / Shift or Ctrl + RMB | Guard / left-hand skill or parry |
| Q / middle click | Lock on |
| Arrows | Equipment selection |
| C / G | Left stick click / gestures |
| Escape | Native game menu |
| Enter/E, Backspace/Space | Confirm, back in detected game menus |
| F1 | Desktop quick launcher |
| F2 | Shared graphics settings |
| F3 | Toggle FPS in window title |
| F4 | Controls and mouse preferences |
| F5 / F6 | Open local saves / logs |
| F10 | Toggle mouse capture |
| F11 | Borderless fullscreen |

These bindings are desktop defaults inspired by familiar action RPG controls;
in-game button remapping may affect corresponding actions. XInput remains
available. The camera uses Raw Input with a per-update relative accumulator
when the existing verified camera hook is available. The fallback uses
a decaying analog-stick signal. No mobile touch-control UI is instantiated;
the original game HUD and native menus remain. Focus loss, launcher dialogs,
detected native menus and manual capture release disengage mouse confinement.
The standard Win32 launcher uses native controls and popup menus, not Android
views. Graphics selections are passed through the shared Enhanced Rendering
setting queue; no separate desktop render implementation is introduced.
Settings are saved atomically in the desktop-only INI.

This is still an unverified development boot path. In particular, the
camera redirect, control mapping, native menu detection, and launcher need
Windows gameplay validation. The remaining interpreter/ABI, movie, Nexus
multiplayer/voice, cooperative shutdown and performance limitations from
Foundation III have not been removed by this input and launcher patch.
No builds, tests or workflow dispatches were run.


## Foundation V — guest execution and ABI

The Windows VM registry now records owned mapping permissions per page,
including commit, discard and protect transitions. Reads of known guest
mappings use bounded direct copies under the mapping lifetime lock rather
than VirtualQuery + ReadProcessMemory on every JIT load. Shared host data
and writes retain OS protection checks (geometry write watch can temporarily
protect those pages). This is a source-level optimization, not a measured
performance result.

The translated thread service now honors supplied guest ARM64 stacks
independently of native Win64 pthread stacks; foreign threads obtain a
guarded fallback stack. Scalar host-to-guest arguments beyond x0–x7/v0–v7
use aligned AAPCS64 stack slots. Reused HLE TLS slots are generation-tagged,
with bounded destructor passes. Instruction-cache changes notify all active
translation contexts and request a halt before owner-thread cache clearing.
This does not provide a global stop-the-world patch protocol.

The fallback interpreter handles a narrow set of user-mode system/cache
instructions, and reports opcode + guest PC for anything else instead of
pretending unknown instructions executed. The Win64 format adapters now
cover narrow scanf/fscanf conversions, UTF-32 wide-string printf conversions
and the registered SDK printf/log/abort entry points. Other variadic cases
(e.g. wide scanf, swprintf, long double), arbitrary unsupported instructions,
C++ stream/locale ABI and guest TLS template layout remain unverified or
incomplete. The SDK data-copy cache no longer reassigns an existing
import's backing storage. No build, boot, tests, or workflow dispatches
were run.


## Foundation VI — Windows media

Windows Media Foundation SourceReader is wired into the same extractor /
decoder interface as Android's NDK media backend. Local, supported movie
containers are decoded to tightly packed RGBA8 video and interleaved PCM16
audio. The existing guest timestamps, input/output events, late-frame drop,
movie playback state, shared NVN texture upload and audio pipeline remain
the consumers. Four bounded guest-visible packet slots per decoder are
recycled only when the output is released or dropped, instead of accumulating
an unbounded queue. File streams can be selected, deselected and sought.
Decoder output buffers returned to the guest use registered VM memory.
Desktop links the Windows system media libraries; Android remains on
MediaCodec/MediaExtractor.

This does not include unsupported proprietary container codecs, memory/reader
data-source variants, dynamic midstream resolution/channel changes, or
verification on Windows N editions (which may need the Media Feature Pack).
Hardware decode is not guaranteed; the RGBA conversion executes on the CPU.
No builds or tests were run. The next remaining major integrations are
Nexus multiplayer, text/voice transport, full C++ ABI parity and shutdown.

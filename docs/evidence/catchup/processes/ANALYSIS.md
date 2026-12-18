<!-- Copyright (c) 2026 Amazon.com and Affiliates. -->
<!-- SPDX-License-Identifier: CC-BY-4.0 -->

# Process model catch-up (Step 3 / #45) — Haiku analysis

Scope: port the upstream Ladybird process model at tag `2026.51.1` (`e73588885f`)
to DeBeOS/Haiku arm64. Work group `processes`. Depends on `core`/`platform`
(#43, #44); PRs target `catchup/2026.51.1`.

Evidence below cites upstream files at `e73588885f`.

## New process model at the target tag

`Libraries/LibWebView/ProcessType.h` enumerates the processes:

```
Browser, UI, Hub, Compositor, WebContent, RequestServer, ImageDecoder,
MediaServer, AudioServer, CameraServer, VideoDecoderServer, WebRTCClient
```

Changes vs the current pin (`90998c5d`):

| Change | Evidence |
|---|---|
| `Hub` added; UI runs it in its own process | `Services/Hub/`, `ProcessType::Hub` |
| `AudioServer`, `VideoDecoderServer`, `CameraServer`, `SystemProbe`, `WebRTCClient` added | `Services/CMakeLists.txt` |
| `ProcessReaper` service added, built on Apple only | `Services/CMakeLists.txt:8` (`if (APPLE)`) |
| `WebWorker` folded into `WebContent` | `Services/WebContent/Worker/`; `ProcessType` has no `WebWorker` |
| `WasmCompiler` removed | `ProcessType` has no `WasmCompiler` |
| Per-OS renderer sandboxes; `RendererSandboxUnimplemented.cpp` gone | `Services/RendererSandbox{Linux,MacOS,Windows}.cpp` |

### Service binaries were renamed

`OUTPUT_NAME` on every service target changed to a `ladybird-*` name. This is
the load-bearing change for the packager and for the headless wrapper.

| CMake target | `OUTPUT_NAME` (built file) | On headless path |
|---|---|---|
| WebContent | `ladybird-render` | yes (renderer) |
| Compositor | `ladybird-gpu` | yes |
| RequestServer | `ladybird-net` | yes |
| ImageDecoder | `ladybird-image` | yes |
| WebDriver | `ladybird-driver` | yes (screenshot host) |
| Hub | `ladybird-hub` | no |
| AudioServer | `ladybird-audio` | no |
| CameraServer | `ladybird-camera` | no |
| MediaServer | `ladybird-media` | no |
| VideoDecoderServer | `ladybird-video` | no |
| WebRTCClient | `ladybird-webrtc` | no |
| SystemProbe | `ladybird-probe` | no |
| ProcessReaper | `ladybird-reaper` (Apple only) | no |

Source: `Services/*/CMakeLists.txt` `set_target_properties(... OUTPUT_NAME ...)`.
CMake *target* names (`WebContent`, `WebDriver`, …) are unchanged, so the
headless build command `ninja WebContent WebDriver` still resolves.

## What Haiku needs, and what upstream already provides

The headless render path builds `WebContent WebDriver` plus their dependency
libraries (`LibWebView`, `LibSandbox`, `LibWebCommon`, …) and the helpers they
spawn (`Compositor`, `RequestServer`, `ImageDecoder`). The launch/connect/reap
infrastructure for that path is upstream-generic and resolves to POSIX on Haiku.

### Launch and connect — covered by upstream generics

`Libraries/LibWebView/Process.cpp::spawn_and_connect_to_process` selects the
transport by platform. Haiku takes the final `#else` (not macOS, not Windows):

```
auto sockets = TRY(Core::System::socketpair(AF_LOCAL, SOCK_STREAM | SOCK_CLOEXEC, 0));
spawn_options.inherited_handles.append({ "ipc"sv, sockets[1] });
process = TRY(Core::Process::spawn(spawn_options));
auto transport = TRY(IPC::Transport::adopt_socket(move(sockets[0])));
```

`Process.cpp::create_ipc_socket` builds a listening `AF_LOCAL` socket; it already
has a no-`SOCK_NONBLOCK` fallback (`ioctl(FIONBIO)` + `fcntl(FD_CLOEXEC)`), which
is the path Haiku uses. `core`'s `ladybird-haiku.patch` already adds
`#include <sys/ioctl.h>` to `Libraries/LibCore/LocalServer.cpp` for the same
reason. Socket paths are `"{runtime_directory}/{process_name}.socket"`
(`Process.cpp::paths_for_process`); `runtime_directory` resolves in `LibCore`
(see Dependencies on `core`).

`Libraries/LibWebView/HelperProcess.cpp` guards its platform-only code
(macOS `xctrace`, Linux `perf`, Linux `ConnectBroker`, mach server name) behind
`#if`; `launch_cpu_profiler` has a proper `#else` that returns an error, and
`feature_process_for` is defined and called only under
`#if MACOS || LINUX || WINDOWS`. Nothing in the generic path is Haiku-hostile.

### Reaping — covered by `ProcessMonitor`

`Libraries/LibWebView/ProcessManager.cpp:84` always constructs a
`ProcessMonitor`, whose constructor registers `SIGCHLD` →
`waitpid(-1, WNOHANG)` on every non-Windows platform
(`Libraries/LibWebView/ProcessMonitor.cpp:21`). That reaps children on Haiku.
The `ProcessReaper` **service** (`Services/ProcessReaper`, `ladybird-reaper`) and
`Process.cpp::watch_with_process_reaper` exist only because the macOS kernel does
not terminate helpers when the parent dies (`Process.cpp:274` comment); both are
compiled under `#if defined(AK_OS_MACOS)` and are not needed on Haiku.
`LibWebView/ProcessReaper.cpp` itself has no platform guards and compiles
harmlessly into `LibWebView` everywhere (it uses `pipe2`).

### Sandbox — already a no-op on Haiku

`Libraries/LibSandbox/Sandbox.cpp` provides generic definitions for every
non-Windows / non-Linux-non-macOS platform:

- `enter(Policy const&)` returns `{}` (`Sandbox.cpp:64-69`, guard
  `!LINUX && !MACOS && !WINDOWS`).
- `prepare_launch(Policy const&)` returns a null `RefPtr` (`Sandbox.cpp:56-62`,
  guard `!WINDOWS`).

`LibSandbox`'s always-compiled sources are `ConnectBroker.cpp` + `Sandbox.cpp`
(`Libraries/LibSandbox/CMakeLists.txt`); `ConnectBroker.cpp`'s body is entirely
under `#if defined(AK_OS_LINUX)`, and `Sandbox.cpp`'s Linux/macOS headers are all
guarded, so both compile on Haiku. Each service's `Sandbox.h`
(e.g. `Services/AudioServer/Sandbox.h`) falls to an inline
`apply_sandbox` → `Sandbox::enter(...)` on non-Linux/macOS, i.e. a no-op.

### SystemProbe and CameraServer — already stub gracefully

- `SystemProbe` compiles only `main.cpp` + `OpenSSLDescription.cpp` on Haiku
  (`Services/SystemProbe/CMakeLists.txt`: the Vulkan/VAAPI/FFmpeg sources are
  gated on `HAS_VULKAN` / `USE_VAAPI` / `LINUX`). `main.cpp` dispatches the
  optional probes through `if constexpr (PlatformFeatures::this_build.*)`, so the
  uncompiled `describe_*` symbols are never instantiated or linked on Haiku.
  Only `describe_openssl()` runs. No Haiku source change is needed.
- `CameraServer` already has a built-in `NoCameras` backend returned by
  `create_platform_camera_backend()` when `CAMERASERVER_PLATFORM_BACKEND` is
  undefined (`Services/CameraServer/CameraBackend.cpp:21-46`); Haiku defines no
  platform backend (no PipeWire, no AVFoundation), so it gets `NoCameras`. No
  Haiku source change is needed.

## The one source change this group owns

`recipe/patches/ladybird-services-haiku.patch` edits `Services/RendererSandbox.h`
only. `Services/WebContent/main.cpp:324` calls
`RendererSandbox::apply_sandbox(...)` unconditionally, and
`Services/WebContent/CMakeLists.txt:37-41` compiles a `RendererSandbox*.cpp` only
for Linux/macOS/Windows, so on Haiku `apply_sandbox` resolves to the inline
generic in the header, which references `WebView::s_ladybird_resource_root` from
`<LibWebCommon/WebView/Utilities.h>`. The patch adds an explicit
`#elif defined(AK_OS_HAIKU)` branch: a logged no-op that drops that include
dependency and makes the absence of confinement visible at run time. This is the
"Haiku renderer-sandbox entry point (no-op with a logged warning)" the issue
accepts, and the unconfined renderer is the recorded KNOWN GAP.

The patch applies on top of `core`'s `ladybird-haiku.patch`; the two touch
disjoint files (`core` does not touch `Services/`).

## Known gaps (recorded)

1. **Renderer runs unconfined on Haiku.** No Landlock/seccomp/macOS-profile
   equivalent is wired up. Tracked as part of #45. A real backend would be a
   `RendererSandboxHaiku.cpp` added to `Services/WebContent/CMakeLists.txt`.
2. **Per-service sandboxes are no-ops on Haiku** (AudioServer, CameraServer,
   VideoDecoderServer, WebRTCClient, MediaServer) via `Sandbox::enter` → `{}`.
   Acceptable for this step; same gap class as (1).
3. **`ProcessReaper` service is not built on Haiku.** Reaping relies on
   `ProcessMonitor` (SIGCHLD/waitpid) and on `die_with_parent` at shutdown; see
   Dependencies on `core`.

## Dependencies to verify on `core`/`platform` (not owned here)

- `Core::ProcessSpawnOptions::die_with_parent` is set `true` on the Haiku path
  (`Process.cpp:321`). Its `LibCore` implementation on Linux uses
  `prctl(PR_SET_PDEATHSIG)`, which Haiku lacks. If unimplemented on Haiku,
  helpers may outlive a crashed parent (a shutdown-cleanliness issue, not a
  "stay up" failure). Verify in `LibCore`.
- `Core::StandardPaths::runtime_directory()` (or the equivalent that feeds
  `paths_for_process`) must return a path short enough for `sockaddr_un`
  (~104 bytes) on Haiku. Verify on-box.
- `LibPlatformFeatures/Build.h` must define `this_build` for Haiku (consumed by
  SystemProbe/VideoDecoderServer/MediaServer via `if constexpr`). Confirm the
  Haiku/generic branch exists (likely `core`/`platform`; media specifics are
  #46).
- `LibSandbox`, `LibCamera`, `libyuv`, `LibPlatformFeatures` must be in the
  version set / dependency build if the non-headless services are packaged
  (native chrome, #48). The headless package does not ship them.

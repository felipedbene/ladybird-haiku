# Chrome Phase 2 — on-box build + render evidence (2026.51.1)

Box `i-0b824c6c152d39bbd` (DeBeOS Haiku arm64, c9g.24xlarge, us-east-2), launched from Warm AMI #2
`ami-0a72b4fcbd80342e6`. Stack applied in `phase_lbpatch` order: core platform patch + services + wasm + audio
(from the warm M2 tree) + `recipe/patches/ladybird-haiku-ui.patch` + `recipe/patches/ladybird-622.patch`, with the
EGL 1.5 shim fix in the angle-shim (PR #68 / processes).

## bin/ladybird builds and runs
`ninja -C build-core ladybird -j32` → `RC=0`, `[1804/1804]`, linked `build-core/bin/ladybird`
(ELF 64-bit arm64, 1656175 bytes). `bin/ladybird --version` → `Version 0.1.0`. Helper processes built:
`ladybird-audio ladybird-gpu ladybird-hub ladybird-image ladybird-media ladybird-net ladybird-probe
ladybird-render ladybird-video` and `headless-shot`.

All UI/Haiku compile errors against the new engine were fixed in the patch (see the chrome commits on
`catchup/chrome`): ShowBookmarksBar enum, console level enum, BrowserProcess hooks, Autocomplete host,
StandardCursor cases, ColorRole, load/close APIs, RemoteResponse init.

## Live renders (full stack: engine + Compositor + RequestServer + the ported UI tree)
Rendered with `headless-shot` over HTTPS (news.ycombinator.com avoided per the RequestServer blank-page bug core is
fixing). Full-page PNGs, not blank:

| File | Site | Size | sha256 |
|---|---|---|---|
| `danluu_com.png` | https://danluu.com/ | 800x7119, 1039142 B | `50a869600f924bee3d11406c67fa5996dddacceedad866e3ebf676a9e6e07161` |
| `w3_org.png` | https://w3.org/ | 584442 B | `f7edb5dcad3c9c957e251f7c69354e6ba7aa0dd1e68926fd533b65f9cad6daec` |

Also staged at `s3://haiku-graviton-668984504585-us-east-2/staging/ladybird-catchup/chrome/evidence/`.

## #6/#7/#10–#15 native-GUI flows — NOT producible on this builder
Those flows drive the native Interface Kit chrome (tabs, bookmarks bar, omnibox, downloads window, find bar,
console window, etc.) and need screenshots of a running window. The box is a **headless** EC2 builder: `app_server`
is installed but not running (no framebuffer), so the native chrome cannot open a window here. `bin/ladybird`
links, loads and runs (`--version`), and the engine renders correctly (above), but the window-level flows require a
**DeBeOS desktop (VNC/remote-desktop) box**. Same environment gap blocks the #622 interactive + RDP validation
(see `../622/README.md`).

## Local build-tree unblocks (NOT in the patch; flagged to other groups)
To get a browsable `bin/ladybird`, two helper processes with unmet deps were dropped from
`Meta/CMake/ladybird_helper_processes.cmake` locally on the box only:
- **CameraServer** — libyuv devel headers were absent; the media devel hpkgs
  (`libyuv_devel-1994-1-arm64.hpkg`, `ffmpeg9_devel-9.1-1-arm64.hpkg`) are now staged by media and can re-enable it.
- **WebRTCClient** — `webrtc-util v0.17.3` fails on Haiku (`nix::ifaddrs` missing); tracked for release.
Neither is needed for the #6/#7/#10–#15 flows. For #49 packaging both must build (install the media devel hpkgs
and resolve webrtc-util).

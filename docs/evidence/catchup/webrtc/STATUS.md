# wg:webrtc status — issue #69

Box: i-0f2cb8e0a041652f1 (lbcu-webrtc-1, c9g.8xlarge, us-east-2), from warm AMI #3.

## Done
- Root cause confirmed from the 2026.51.1 tree on the box: `nix` 0.26.4 does not
  expose `pub mod ifaddrs` on Haiku (gated in `src/lib.rs`); `webrtc-util` 0.17.3
  calls `nix::ifaddrs::getifaddrs()` on all non-Windows targets; `libc` 0.2.190
  already has Haiku `getifaddrs`/`ifaddrs`.
- The current Haiku patch set drops `WebRTCClient` (and `CameraServer`) from
  `ladybird_helper_processes` (Meta/CMake/ladybird_helper_processes.cmake).
- Vendored `nix` 0.26.4 into `recipe/vendor/nix-0.26.4/` with `target_os = "haiku"`
  added to the `pub mod ifaddrs` cfg list (the only cfg change needed; `ifaddrs.rs`
  generic branch and `net::if_` already handle Haiku).

## Done (cont.)
- `recipe/patches/ladybird-webrtc-haiku.patch` created: re-adds WebRTCClient to the
  helper set, adds `[patch.crates-io] nix = { path = "vendor/nix-0.26.4" }` and the
  vendor exclude, and drops the vendored nix crate into the lb tree at
  `vendor/nix-0.26.4/`. Wired into `OPTIONAL_PATCHES` right after
  `ladybird-net-haiku.patch`. `git apply --check` passes on the post-earlier-patch tree.
- Built the WebRTCClient service on the box: `bin/.../libexec/ladybird-webrtc` links
  (rc=0, zero errors) and starts (`--help`, rc=0). The nix ifaddrs cfg + a Haiku-scoped
  `allow(dead_code, unused_imports)` were the only crate-stack changes needed; no further
  Haiku breaks in webrtc-util / webrtc / str0m / the rest of the stack. See `build.txt`.

## Proof — data-channel loopback (box i-0f2cb8e0a041652f1, Haiku arm64)
`headless-shot file:///boot/home/loopback.html` (two RTCPeerConnections in one page,
pc1 creates a data channel, pc2 echoes). Screenshot after 12s (`loopback.png`):

```
WEBRTC-LOOPBACK-OK
pc2 ice=checking
pc1 ice=checking
pc2 ice=connected
pc1 ice=connected
pc1 dc OPEN
pc1 recv: echo:hello-haiku
```

Full ICE completes on both peers, the data channel opens, and the message round-trips
through the WebRTCClient helper (`libexec/ladybird-webrtc`) on Haiku. Result: DONE.
Evidence: `loopback.png`, `loopback.html`, `loopback-run.log`, `build.txt`.

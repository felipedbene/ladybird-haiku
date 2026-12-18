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

## Next
- Wire the vendored nix via `[patch.crates-io]` and re-add WebRTCClient to the
  helper set in a new `recipe/patches/ladybird-webrtc-haiku.patch`.
- Build WebRTCClient on the box; fix further Haiku breaks in the WebRTC crate stack.
- Prove a data-channel loopback connects on the box.

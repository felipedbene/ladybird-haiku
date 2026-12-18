# Upstream nix PR (one-line change) — do not open yet

Repo: https://github.com/nix-rust/nix

Change: add `target_os = "haiku"` to the `#[cfg(any(...))]` guard on `pub mod ifaddrs`
in `src/lib.rs` (the `feature! { #![feature = "net"] ... }` block).

Rationale: Haiku's `libc` (0.2.190+) already provides `getifaddrs`/`freeifaddrs` and a
`struct ifaddrs` whose `ifa_dstaddr` matches the generic (non-iOS/macOS) branch already
used by `src/ifaddrs.rs`; `net::if_::InterfaceFlags` already carries Haiku cfgs
(`#[cfg(not(target_os = "haiku"))] IFF_DEBUG`). The module compiles unchanged on Haiku
once the gate admits it. Still missing as of nix 0.32.0.

Suggested PR title: `ifaddrs: enable on Haiku`

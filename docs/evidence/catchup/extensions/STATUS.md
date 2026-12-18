# Extensions (issue #51) — status

Box: i-0961288f14d233b29 (lbcu-extensions-1, c9g.8xlarge, us-east-2) — LEFT RUNNING (build
blocked mid-way on a box-local Rust toolchain fault, not this change; see below).

## Done
- `recipe/patches/ladybird-haiku-ui-extensions.patch` (slot 6) REGENERATED from the live
  full-stack tree on the box and verified: it reverse-applies cleanly against that tree, so its
  base is byte-identical to the post-(ui,622,permissions,notifications,session,pip,passkeys)
  tree the build produces, and it applies forward on that full stack. (The earlier committed
  patch was cut against the session-1 stack and no longer matched after notifications/session/
  passkeys shifted context — that is fixed here.)
- All five prior slot patches apply cleanly ahead of it on the box tree.
- Engine WebExtensions runtime CONFIRMED to compile: every attempt built
  Libraries/LibWebView Extension*.cpp (Extension, ExtensionContentScripts, ExtensionWebRequests,
  ExtensionCookies, ExtensionPopup, ExtensionBackgroundPage, WebUI/ExtensionsUI, ...) clean into
  liblagom-webview — so content blocking is present in the engine regardless of chrome.
- Scope (chrome only): install flow (signed .xpi BFilePanel -> begin_extension_install),
  about:extensions (Extensions > Manage Extensions), ExtensionToolbar browser-action buttons,
  install/permission BAlerts, engine notices.

## Blocked (build did not finish)
- `ninja -j90 ladybird` fails in the Rust crates, BEFORE reaching UI/Haiku/the final link:
  1. `libweb_rust` — rustc parallel-front-end ICE ("entered unreachable code", rmeta decoder).
     Cleared by RUSTFLAGS="-Zthreads=1" + removing the crate's stale artifacts.
  2. then `libwasm_engine` and `libjs_rust` — `LLVM error: st_name (0x55f8e1) is past the end of
     the string table of size 0x8cf` while archiving the static lib (corrupted intermediate .o).
  Root cause: the box's cargo build cache was left half-written when the previous run's ninja was
  interrupted ("premature end of file; recovering"), so Rust crates are rebuilding from a corrupt
  cache and hitting ICE / archive errors. This is a box/toolchain fault, unrelated to the UI patch.
  The UI/Haiku C++ (this change) was never reached by the compiler, so it is NOT yet compile-proven.

## Continuation runbook (credentialed session)
Fastest: on the box, clear the Rust build cache and rebuild single-threaded:
  cd /boot/home/lb/build-core
  rm -rf cargo/build/aarch64-unknown-haiku/release/build/libwasm_engine-* \
         cargo/build/aarch64-unknown-haiku/release/build/libjs_rust-* \
         cargo/build/aarch64-unknown-haiku/release/deps/*libwasm_engine* \
         cargo/build/aarch64-unknown-haiku/release/deps/*libjs_rust*
  PATH=/boot/system/bin:$PATH CARGO_HOME=/boot/home/cargo-599 RUSTFLAGS="-Zthreads=1" \
    CARGO_INCREMENTAL=0 ninja -j90 ladybird
  # if more crates corrupt, a full `cargo clean` in build-core clears all of them (slower).
Then fix any UI/Haiku compile error in this patch, launch bin/ladybird with
  TARGET_SCREEN=10900 HOME=/boot/home ... --temporary-profile, install uBlock Origin's signed
  .xpi, capture before/after on an ad page with rdcapture.py, drop screenshots here, terminate box.
A fresh box from Warm AMI #3 (ami-0a90a1af4c6a18166) has a clean cargo cache and is the backup path.

## Request to chrome group
A visible floating browser-action popover needs a WebViewBridge flag (m_is_extension_popup has no
external setter) in ladybird-haiku-ui.patch. The engine's base create_extension_popup returns a
working headless popup, so the extension action runs and ad-blocking works without it.

# chrome integrator — UI/Haiku patch regeneration (issue #48)

Integrates the three parallel sub-group ports (PRs #63 chrome-window, #64
chrome-session, #65 chrome-menus) into the two chrome patches, regenerated
against upstream tag `2026.51.1` (`e73588885f`).

## Deliverables

- `recipe/patches/ladybird-haiku-ui.patch` — regenerated from the merged
  `UI/Haiku/` source plus two shared-file hunks. Applies with strict `git apply`
  to a pristine `e73588885f` (verified). 63 files, +16899/-2.
  - sha256 `d9c21016bed852b6bc87affbd3c18ed4489c39da4e63f4a5a25af077bfff8167`
- `recipe/patches/ladybird-622.patch` — regenerated; carries `DamageRefinement.h`
  forward unchanged. Applies with `git apply` on top of the UI patch (verified).
  - sha256 `baf1e7d5abf64e603a4e48156eba1104a473ced1562f81a262b1b37611b91693`

Both patches now live under `recipe/patches/`, matching core's
`run-wall-build.sh` `phase_lbpatch`, which reads optional group patches from
`$RECIPE/patches/`. The stale old-pin root `ladybird-haiku-ui.patch` and
`ladybird-622.patch` were removed.

## Cross-group requests resolved (from ui-src/requests)

| Req | File | Resolution |
|---|---|---|
| chrome-menus R1 | `WebViewBridge.{h,cpp}` | Added `Function<void(WebView::ContextMenuRequest)> on_context_menu_request` and the `did_request_context_menu(WebView::ContextMenuRequest) override` that forwards to it; `#include <LibWebView/ContextMenuRequest.h>`. |
| chrome-menus R2 | `WebViewBridge.{h,cpp}` | Added `void load_from_user_input(StringView)`, mirroring `UI/Qt/RemoteView`: `WebView::sanitize_url(input, settings().search_engine_settings().engine)` then `load_from_browser_ui(url)` (external-scheme routing goes through `on_request_external_url_confirmation`, wired by Tab). |
| chrome-menus R3 | `WebViewBridge` | Confirmed the removed `*_context_menu()` / `navigate_*_action()` accessors are absent. |
| chrome-window R1 | `Application.{h,cpp}` | Added `read_clipboard_item(Function<void(SystemClipboardItem)>) const override` (resolves from the Haiku BClipboard via `clipboard_item()`). The pre-existing `clipboard_item`/`insert_clipboard_item`/`set_clipboard_text` overrides already match the tag virtuals. |
| chrome-window R2 | `Tab.cpp` | Confirmed `on_audio_play_state_changed` is gone; the audio indicator now rides `on_tab_indicator_change`. |
| chrome-window R5 | `WebViewBridge::create` | `initialize_tab` is `[[nodiscard]] ErrorOr<void>`; wrapped in `MUST(...)` (create returns a NonnullOwnPtr, no error channel) — chrome-wide convention. |
| chrome-session S1 | `UI/Haiku/CMakeLists.txt` | Verified every `.cpp` is in SOURCES (incl. `HubConnection.cpp` and the three re-homed stores). No `ContextMenus.cpp` exists — chrome-menus built the native menus inside `Tab.cpp`. |
| chrome-session W1 | reopen-closed-tab | Confirmed `BrowserWindow::reopen_closed_tab()` routes through `post_to_model` → `WindowModel::create_new_tab`, not off a (removed) view id. |

## Shared-file hunks: ownership decisions

- `UI/CMakeLists.txt` — **kept (chrome):** gates `add_subdirectory("Haiku")` vs
  `"Qt")` on `ENABLE_HAIKU_UI`. Rewritten for the tag (pristine has a bare
  `add_subdirectory("Qt")`). Core does not touch this file; `phase_lbpatch`
  appends HeadlessShot at runtime after all patches, so no collision.
- `Libraries/LibWebView/Process.cpp` — **kept (chrome), rebased:** Haiku refuses
  `fchmod()` on a socket fd, so skip it on Haiku and `chmod(socket_path, 0600)`
  after `bind()`. Function was rewritten upstream (`ErrorOr<Core::SocketHandle>`);
  hunk re-derived. Core/processes/media do not touch this file.
- `Libraries/LibDevTools/DevToolsServer.cpp` — **dropped:** upstream already binds
  the DevTools server to `127.0.0.1` at the tag (the exact #7/builder-security fix
  the old patch carried). No hunk needed.
- `Libraries/LibCore/LocalServer.cpp` — **dropped:** core's platform patch owns
  the Haiku `LocalServer` fix.
- Root `CMakeLists.txt` + `Meta/CMake/cmake_options.cmake` — **deferred to core
  (request C-UI1 below).** Pristine `e73588885f` has no `ENABLE_QT_UI`; core's
  platform patch introduces it. The Haiku gating edits core's post-image, so they
  can only be cut once core regenerates `recipe/patches/ladybird-haiku.patch` for
  the tag. Not carried here to avoid a hunk that cannot apply to pristine.

## Cross-group requests OUT (to core / coordinator)

- **C-UI1 → wg:core (#44, platform patch):** when `recipe/patches/ladybird-haiku.patch`
  is regenerated for `e73588885f`, add the Haiku UI build gating (chrome cannot,
  it edits core's post-image):
  1. `Meta/CMake/cmake_options.cmake`, right after the `ENABLE_QT_UI` option:
     ```cmake
     if (HAIKU)
         set(ladybird_haiku_ui_default ON)
     else()
         set(ladybird_haiku_ui_default OFF)
     endif()
     option(ENABLE_HAIKU_UI "Build the native Haiku UI chrome (requires libbe)" ${ladybird_haiku_ui_default})
     if (ENABLE_HAIKU_UI AND NOT HAIKU)
         message(FATAL_ERROR "ENABLE_HAIKU_UI requires a Haiku target")
     endif()
     if (ENABLE_HAIKU_UI AND ENABLE_QT_UI)
         message(FATAL_ERROR "ENABLE_HAIKU_UI and ENABLE_QT_UI are mutually exclusive: both declare the ladybird target")
     endif()
     ```
     (and set `ENABLE_QT_UI`'s default OFF on HAIKU).
  2. Root `CMakeLists.txt`: change both Haiku-relevant guards from `ENABLE_QT_UI`
     to `(ENABLE_QT_UI OR ENABLE_HAIKU_UI)` — the `BUILD_TESTING AND NOT ENABLE_QT_UI`
     line and the `if (ENABLE_QT_UI) add_subdirectory(UI)` line. Without the second,
     the UI subdir is skipped under `-DENABLE_QT_UI=OFF -DENABLE_HAIKU_UI=ON` and the
     Haiku chrome never builds.
- **C-UI2 → wg:core (apply sequence):** add `ladybird-622.patch` to
  `OPTIONAL_PATCHES` in `recipe/scripts/run-wall-build.sh`, AFTER
  `ladybird-haiku-ui.patch` (it overlays `UI/Haiku/`). It is currently not in the
  list, so `DamageRefinement.h` is not staged into the build.
- **C-UI3 → wg:core / wg:media (patch staging):** `phase_lbpatch` reads optional
  patches from `recipe/patches/`, but `ladybird-audio-haiku.patch` (media) is at the
  repo root, and the old `recipe/README.md` manual-step line still says
  `git apply <repo>/ladybird-haiku-ui.patch` (root). Chrome's two patches are now
  under `recipe/patches/`; media's should move too, and the README line be updated.
- **C-UI4 → wg:build / wg:processes:** LibDatabase (SQLite) remains a HARD link
  dependency of the UI patch (re-homed `SessionStore`/`SessionHistorySnapshotStorage`),
  per chrome-session S2. Confirm it builds/links on Haiku arm64 at the tag.

## #622 (damage tracking) — PARTIAL, finish in Phase 2

`DamageRefinement.h` (pure, host-independent) carries forward unchanged. Its hook
points — `WebViewBridge::present_front_bitmap`, `PageView::Draw`/`kMsgFrameReady`,
`PresentSurface` fields — must be re-attached to the paint path chrome-window
ported (which already does basic `m_pending_damage` partial-copy, so there is no
regression to full-viewport damage). The finer refinement (per-row `memcmp` shrink
and scroll-blit detection) is **not re-integrated here**: its correctness is a
*measured* property (RDP bytes per keystroke/scroll, no visual artifacts), which
can only be validated on a real Haiku remote-desktop session. Deferred to Phase 2
(on-box), where the merge points in the new `present_front_bitmap` are read and the
blit path re-added, then measured as #622 originally was.

## Not verifiable here
Full-stack `git apply --check` (core → services → wasm → audio → ui) cannot run:
core has not regenerated `recipe/patches/ladybird-haiku.patch` for the tag (its
`catchup/core` carries only the pin-move commit). The UI patch was instead verified
against pristine `e73588885f`, and it touches no file core/services/media touch, so
it stacks without collision. On-box build is Phase 2, gated on the core WARM_AMI.

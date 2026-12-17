# UI/Haiku chrome rebase — port status and plan (issue #48)

Status: **PARTIAL (Phase 1 in progress).** Read `api-changes.md` first.

## Bottom line

The upstream chrome contract the Haiku port was built on changed deeply between
pin `90998c5d` and tag `2026.51.1`: the abstract `WebView::Action`/`WebView::Menu`
data model was deleted (context menus are now built natively from
`WebView::ContextMenuRequest`), `SessionStore` was rewritten as a LibDatabase-
backed event store, `BookmarkStore`/`SessionStore`/`SessionHistorySnapshotStorage`
moved from `LibWebView` into the UI, and `ViewImplementation.h` absorbed 189
commits (+660 lines) that removed four callbacks the chrome wired and added ~30.

This is an architectural rebase, not a mechanical one. It cannot be verified
without the Haiku compiler, and Phase 2 (the on-box build) is blocked until
wg:core (#45) lands and stages the core tree tarball. What is delivered here is
the foundation that does not need a compiler to get right, plus the exact map and
plan for the rest.

## Delivered in this branch

1. `api-changes.md` — complete, header-verified API-change map.
2. `rehomed/UI/Haiku/{BookmarkStore,SessionStore,SessionHistorySnapshotStorage}.{h,cpp}`
   — the three moved stores UI/Haiku actually uses, re-homed from the tag's
   `UI/Qt` versions (namespace already `Ladybird`; `#include <UI/Qt/…>` rewritten
   to `#include <UI/Haiku/…>`; no Qt headers pulled in — verified UI-neutral).
   These drop straight into `UI/Haiku/` and belong in the regenerated
   `ladybird-haiku-ui.patch` with three new `CMakeLists.txt` `SOURCES` entries.
3. `#622` disposition: **rebase, not drop** (see api-changes.md §5).

## Remaining work, per file (the regenerated `ladybird-haiku-ui.patch`)

Order chosen so the tree links early (stub the feature surfaces, then fill in).

| File | Lines | Change class | What to do |
|---|---|---|---|
| `CMakeLists.txt` (UI/Haiku) | — | mechanical | add the 3 re-homed stores to `SOURCES`; add stubs below as created |
| `Bookmarks.{h,cpp}` | 210 | moderate | `#include <UI/Haiku/BookmarkStore.h>`; `WebView::BookmarkStore`→`BookmarkStore`; pass `WebView::FaviconStore&` (from `WebView::Application`) to `create`; new `add_/edit_bookmark` params default so call sites still build |
| `Application.{h,cpp}` | 776 | **large** | rewrite SessionStore use against the event model (`window_opened`/`tab_opened`/`update_tab_state`/`take_launch_plan`); needs a `Database::Database` for the persistent variant, or `SessionStore::create()` for the in-memory one to start |
| `WindowModel.{h,cpp}` | 343 | **large** | same SessionStore rewrite; thread `SessionWindowId`/`SessionTabId` |
| `Tab.{h,cpp}` | 1149 | **large** | delete `<LibWebView/Menu.h>` and all `WebView::Menu`/`Action`/`Separator`; build native `BPopUpMenu` from `WebView::ContextMenuRequest` (model on `UI/Qt/ContextMenus.cpp`); re-check every ViewImplementation hook signature |
| `BrowserWindow.{h,cpp}` | 2168 | **large** | re-check every wired callback vs NEW `ViewImplementation.h`; drop `on_audio_play_state_changed`, `on_request_tooltip_override`, `on_stop_tooltip_override`; menu-bar actions no longer come from `WebView::Menu` |
| `TabStrip.{h,cpp}` | 914 | moderate | tab indicators now via `on_tab_indicator_change`; pin via `on_request_pin`/`on_pin` |
| `WebViewBridge.{h,cpp}` | 528 | **large** | present from the NEW backing-store model (`server_did_paint`, `backing_stores()`, `displayed_frame()`, `install_backing_stores`); keep `on_ready_to_paint` |
| `PageView.{h,cpp}` | 660 | **large** | same backing-store repaint; re-attach `DamageRefinement` hooks |
| `PresentSurface.h` | 75 | moderate | adapt to `Gfx::SharedImage` backing store |
| `main.cpp` | 148 | small | `WebView::Application` init / arg parsing drift |
| `Dialogs.{h,cpp}` | 405 | moderate | file/color/select/date pickers; new `on_request_date_picker`, select-dropdown close hook |
| `ConsoleWindow`, `FindBar`, `SuggestionWindow`, `SecurityButton`, `LoadProgressView`, `DownloadManager/DownloadsWindow`, `PrintSupport`, `ProfilePrompt`, `CrashOverlay`, `GeolocationProviderHaiku`, `KeyMapping`, `Messages.h` | — | re-check | mostly consume stable APIs; verify each include and callback still resolves |

### New capability surfaces (stub first; fill under #51–#58)
`PermissionManager` (#53), `NotificationManager` (#54), `TabDiscarder` (#55),
picture-in-picture (#56), passkeys/WebAuthn (#52), accessibility tree (#58),
Hub connection. Stub the new `on_request_*` callbacks to no-ops so the tree
links, then implement per feature issue. None are required for #48's Done-when
(browser opens and #6/#7/#10–#15 flows pass).

## `ladybird-622.patch` plan
`DamageRefinement.h` carries forward unchanged. Re-point its call sites in
`WebViewBridge.cpp`/`PageView.cpp` onto `server_did_paint`'s `damage_rect` and
the `displayed_frame()` buffer. Regenerate the patch after the WebViewBridge/
PageView port compiles.

## Cross-group requests
- **C1 → wg:build / wg:processes:** the NEW `SessionStore` requires **LibDatabase**
  (SQLite) in the Haiku build. Confirm LibDatabase builds and links on Haiku arm64
  at the tag, or we fall back to `SessionStore::create()` (non-persistent,
  in-memory) and lose session restore (#55). Please confirm which.
- **C2 → wg:core (#45):** need the ported-core tree tarball at
  `s3://haiku-graviton-668984504585-us-east-2/staging/ladybird-catchup/core/`
  plus the final `recipe/patches/ladybird-haiku.patch` so the UI patch's shared
  files (`CMakeLists.txt`, `Meta/CMake/cmake_options.cmake`,
  `Libraries/LibCore/LocalServer.cpp`, `Libraries/LibWebView/Process.cpp`) land
  in a matching state. Phase 2 build is blocked on this.
- **C3 → wg:audio-media (#46):** `on_audio_play_state_changed` is gone; now-playing
  state is `MediaSessionCoordinator`/`NowPlayingInfo` in LibWebView. If the Haiku
  chrome should show playback state, that hook is theirs to define.

## Phase 2 (when unblocked)
Launch method (coordinator steer, 2026-12-17): launch `lbcu-chrome-1` from
**Warm AMI #2** — the id recorded by wg:core at M2 in
`s3://haiku-graviton-668984504585-us-east-2/staging/ladybird-catchup/core/WARM_AMI`
(one line) — as **`c9g.24xlarge`**, via
`/Users/benfelip/Projects/Haiku-Graviton/graviton/scripts/haiku-launch --ami <id> --disk 300`.
This replaces the tarball restore (tarball stays optional). Then apply
core + processes + this UI patch + 622, build `bin/Ladybird`, and re-run the
evidence flows in `docs/evidence/6`, `7`, `10`–`15` on a real Haiku screen.
Stage artifacts to S3 before terminating the box.

Gate still closed as of 2026-12-17 14:47 CST: `catchup/core` has only the
pin-move commit (`3adfd8e`), no M2 milestone, and the `WARM_AMI` marker is not
yet in S3. Phase 2 cannot start until core records M2 + the warm AMI.

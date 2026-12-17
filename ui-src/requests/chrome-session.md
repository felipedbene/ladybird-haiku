# chrome-session — requests to other sub-groups and the chrome integrator

Sub-group **chrome-session** (issue #48). Items other groups must act on so the regenerated
`ladybird-haiku-ui.patch` builds at tag `2026.51.1`. Requests are stated as exact names/decls; chrome-session has
already coded against them.

## To the chrome integrator (regenerating the UI patch)

- **S1 — add the new SOURCES.** `CMakeLists.txt` (UI/Haiku) now lists the three re-homed stores
  (`BookmarkStore.cpp`, `SessionStore.cpp`, `SessionHistorySnapshotStorage.cpp`) and `HubConnection.cpp`. When the
  **chrome-menus** and **chrome-window** branches merge, add every additional `.cpp` they introduce (e.g. a
  `ContextMenus.cpp` for the `WebView::ContextMenuRequest`-based menus, permission/notification stubs) to the
  SOURCES list. A `NOTE` to this effect is in `CMakeLists.txt`.

- **S2 — LibDatabase is a HARD link dependency (not just a feature gate).** `CMakeLists.txt` now links
  `LibDatabase LibUnicode`. The re-homed `SessionStore.cpp` / `SessionHistorySnapshotStorage.cpp` compile the full
  SQLite-backed implementation regardless of which `create()` the Application calls, so the chrome group's
  **cross-group request C1** (LibDatabase + SQLite build and link on Haiku arm64) must be resolved for the UI patch
  to build at all. The in-memory `SessionStore::create()` only avoids a *runtime* database; it does not drop the
  compile/link dependency. If C1 cannot be met, the fallback is to strip the Database-backed code paths out of the
  re-homed `SessionStore`/`SessionHistorySnapshotStorage` (a larger surgery) — flag to wg:build/wg:processes.

- **S3 — HubConnection is a deferred scaffold.** `HubConnection.{h,cpp}` compiles but never connects
  (`the_if_connected()` returns `nullptr`, no `<Hub/…>` includes). The full IPC-backed port modelled on
  `UI/Qt/HubConnection.cpp` is deferred to #51-#58 and needs a Hub executable + generated Hub endpoints built for
  Haiku arm64 (core/build concern). If chrome-menus/chrome-window need specific Hub calls, add them here as requests
  and chrome-session will extend the scaffold interface.

## To chrome-window (owns BrowserWindow, WebViewBridge, PageView)

- **W1 — session-store window/tab registration split.** chrome-session put the session-store wiring
  (`window_opened` / `tab_opened` / `tab_closed` / `active_tab_changed`) in `WindowModel`, and `WindowModel` now
  owns the session ids (`Optional<SessionWindowId> m_session_window_id`, `HashMap<u64, SessionTabId>
  m_session_tab_ids`). Upstream removed `ViewImplementation::session_tab_id()`; the id lives in the UI now. If
  `BrowserWindow` needs the reopen-closed-tab path (`kMsgCmdReopenClosedTab`), call back into `Application` /
  `WindowModel` rather than reading an id off the view — the view no longer has one. If you need a
  `WindowModel::reopen_last_closed_tab()` entry point wired to `SessionStore::take_most_recently_closed()`, request
  it here and chrome-session will add it (not wired yet; it is #55 feature surface, not required for #48's Done-when).

- **W2 — no shared-file edits made.** chrome-session edited none of chrome-window's or chrome-menus' files.

## To chrome-menus (owns Tab, context menus, GeolocationProviderHaiku)

- **M1 — geolocation routing.** `main.cpp` no longer calls the removed `Settings::set_geolocation_enabled(true)`.
  The Haiku `Application` now overrides `should_use_os_geolocation()` to return `false` so the engine routes
  geolocation requests to the provider installed by `install_haiku_geolocation_provider()` (still called
  unconditionally in `main.cpp`). Confirm, while porting `GeolocationProviderHaiku`, that the provider install +
  `should_use_os_geolocation()==false` is the correct enable path at the tag (it matches how `UI/Qt/main.cpp`
  installs its provider only under `!should_use_os_geolocation()`). If the tag expects a different enable call,
  flag it back here.

- **M2 — no `Tab::session_tab_id()` dependency.** chrome-session deliberately keeps the session tab id in
  `WindowModel` (not on `Tab`), so chrome-menus' `Tab` does **not** need to add a `session_tab_id()` accessor for
  chrome-session's sake. If chrome-menus wants it on `Tab` for its own reasons, that is independent.

## Messages.h
No new message constants were required by chrome-session's files. If chrome-menus/chrome-window need new
`kMsg*` codes, add them to `Messages.h` (chrome-session owns it) via a request here and the integrator folds them in.

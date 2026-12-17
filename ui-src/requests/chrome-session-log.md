# chrome-session — per-file upstream-header verification log

Sub-group **chrome-session** of work group **chrome** (epic #42, issue #48). Ports the plain `ui-src/UI/Haiku/`
files it owns from upstream pin `90998c5d` to tag `2026.51.1` (`e73588885f`). No compiler is available (the core
tree has not landed and `s3://…/ladybird-catchup/core/WARM_AMI` does not exist as of this work), so every API below
was checked by reading the actual NEW header at the tag in a blobless clone (`chrome/new`, `git describe` =
`2026.51.1`). "OLD" = the pin, "NEW" = the tag. Reference desktop chrome: `UI/Qt` at the tag.

## Owned files and their disposition

| File | Disposition |
|---|---|
| `Application.{h,cpp}` | **ported** (store ownership, session_store call, virtual-signature drift) |
| `WindowModel.{h,cpp}` | **ported** (session event model; session ids moved into the model) |
| `main.cpp` | **ported** (store creation, geolocation setter removed) |
| `Bookmarks.{h,cpp}` | **ported** (store re-home, accessor, `edit_bookmark` signature) |
| `DownloadManager.{h,cpp}` | **ported** (observer signature) |
| `CMakeLists.txt` | **ported** (3 re-homed stores + HubConnection; LibDatabase/LibUnicode link) |
| `HubConnection.{h,cpp}` | **created** — deferred non-connecting scaffold (reason below) |
| `BookmarkStore.{h,cpp}` | re-homed from NEW `UI/Qt` by wg:chrome; tag-faithful, no change |
| `SessionStore.{h,cpp}` | re-homed from NEW `UI/Qt` by wg:chrome; tag-faithful, no change |
| `SessionHistorySnapshotStorage.{h,cpp}` | re-homed from NEW `UI/Qt` by wg:chrome; tag-faithful, no change |
| `BookmarksBar.{h,cpp}` | **verified no change** — pure Haiku UI, no LibWebView surface |
| `BookmarksWindow.{h,cpp}` | **verified no change** — pure Haiku UI, no LibWebView surface |
| `DownloadsWindow.{h,cpp}` | **verified no change** — only `file_downloader().cancel_download(u64)`, both present at tag |
| `PrintSupport.{h,cpp}` | **verified no change** — Translation Kit + BPrintJob only |
| `ProfilePrompt.{h,cpp}` | **verified no change** — pure Haiku BWindow |
| `Messages.h` | **verified no change** — no API drift; no new constants requested yet |

## Headers read at the tag, per change

### Classes moved out of LibWebView into the UI
- `Libraries/LibWebView/Application.h` (tag): `bookmark_store()`, `session_store()`, `favicon_store()` **removed**
  from `WebView::Application` (present at OLD lines 131/177; absent at NEW). `settings()` **kept** (NEW line 103).
  `profile()` **kept** (NEW line 104). `default_session()` **kept** (NEW line 321), `file_downloader()` (533),
  `process_manager()` (340), `reset_private_browsing_session()` (375), `process_did_exit()` (577).
- `Libraries/LibWebView/BrowsingSession.h` (tag): struct has **no `session_store` member** (cookie_jar, storage_jar,
  permission_manager, … only). So `default_session().session_store->…` no longer exists → routed to the UI store.
- `UI/Qt/Application.h` (tag) lines 113/116/120, 423-427: the UI owns `m_bookmark_store`, `m_session_store`,
  `m_private_session_store`, `m_favicon_store`, `m_private_favicon_store`, with static accessors. Mirrored into
  `UI/Haiku/Application`.
- `Libraries/LibWebView/Application.cpp` (tag) lines 414/797/836: base `initialize()` still calls `create_profile()`
  and builds `m_settings` from `profile().paths().config` **without any Hub**. Confirms the Haiku Application can
  build its stores directly from `WebView::Application::profile().paths()` (no Hub needed for #48).
- `Libraries/LibWebView/Profile.h` (tag) lines 33-54: `ProfilePaths { ByteString config; ByteString data; }`,
  `paths()` accessor. Used to build the `Bookmarks.json` path.

### BookmarkStore (re-homed header read: `ui-src/UI/Haiku/BookmarkStore.h`)
- Namespace is `Ladybird` (not `WebView`); `BookmarkItem` is `Ladybird::BookmarkItem`.
- `static BookmarkStore create(ByteString bookmarks_path, WebView::FaviconStore&)` — now needs a FaviconStore.
- `add_bookmark(URL, Optional<String> title, Optional<String> favicon_hash, Optional<String const&> target = {},
  bool favicon_is_site_fallback = false)` — the 3-arg call site still compiles.
- `edit_bookmark(StringView id, URL, Optional<String> title, Optional<String> favicon_hash, bool = false)` — gained
  a **required** `favicon_hash` before the defaulted bool; the old 3-arg call does **not** compile → pass `{}`.
- `root_items()`, `remove_item(StringView)` unchanged.
- `WebView::Application::settings().appearance().show_bookmarks_bar` / `set_appearance()` — `settings()` kept, so the
  bookmarks-bar visibility path is unchanged.

### SessionStore (re-homed header read: `ui-src/UI/Haiku/SessionStore.h`)
- Namespace `Ladybird`; `using SessionWindowId = i64; using SessionTabId = i64;` (lines 24-25).
- Event model: `window_opened() -> ErrorOr<SessionWindowId>` (172), `tab_opened(TabOpened, Optional<ReopenedTab>) ->
  ErrorOr<SessionTabId>` (177), `update_tab_state(TabStateUpdate)` (178), `tab_closed(TabClosed) -> ErrorOr<void>`
  (179), `active_tab_changed(SessionTabId)` (188), `application_quitting()` (189), `take_launch_plan()` (214).
- `struct TabClosed { SessionTabId tab_id; UnixDateTime closed_at; KeepForReopening keep_for_reopening; }` — keeps
  `.closed_at`, so the existing initializer is field-compatible.
- `struct TabOpened { Optional<SessionWindowId> window_id; URL::URL initial_url; Optional<i64> insertion_index;
  IsActive is_active; }`; `enum class IsActive` is a member (line 112) → `SessionStore::IsActive::Yes`.
- `static ErrorOr<NonnullOwnPtr<SessionStore>> create(Database::Database&, SessionLaunchPolicy = None)` (persistent)
  and `static NonnullOwnPtr<SessionStore> create()` (in-memory, 168). The Application uses the in-memory one.
- `SessionStore.cpp` / `SessionHistorySnapshotStorage.cpp` `#include <LibDatabase/ResultRow.h>` and reference
  `Database::Database`/`Database::ResultRow`/`Database::Migration` throughout → **hard LibDatabase link dependency**
  even for the in-memory variant. `Libraries/LibDatabase/CMakeLists.txt` target is `LibDatabase`, which links SQLite3.

### ViewImplementation (tag `Libraries/LibWebView/ViewImplementation.h`)
- `session_tab_id()` / `set_session_tab_id()` / `clear_session_tab_id()` / `m_session_tab_id` — **removed** at the
  tag (present at OLD lines 175-177, 834). The session tab id now lives in the UI layer (Qt keeps it on `Tab`,
  `UI/Qt/Tab.h` lines 111-113, 283). WindowModel now owns `HashMap<u64, SessionTabId>` + `Optional<SessionWindowId>`.
- `active_web_view()` — **kept** (still called by base `Application.cpp:3514`); override retained.

### WebView::Application virtuals (tag `Libraries/LibWebView/Application.h`)
- `active_window_web_views()` — **removed** (OLD line 229). Nothing in the Haiku tree calls the Application version
  (`WindowModel::activate_tab_with_url` is a separate method) → override + definition dropped.
- `activate_tab_with_url(URL::URL const&)` — base virtual **removed** (OLD line 230; at the tag it is a non-virtual
  UI method, `UI/Qt/Application.h:313`). Override + definition dropped.
- `open_blank_new_tab(Web::HTML::ActivateTab, ViewImplementation const* = nullptr, MayBePrivate = Yes) const` (444) —
  gained two trailing defaulted params. `enum class MayBePrivate` at line 440. Override signature updated.
- `open_url_in_new_tab(URL::URL const&, Web::HTML::ActivateTab, ViewImplementation const* source_view = nullptr)
  const` (445) — gained trailing `source_view`. Updated.
- `open_navigation_in_new_tab(PreparedNavigationDescriptor, ActivateTab, ViewImplementation const* = nullptr) const`
  (448) — gained trailing `source_view`. Updated.
- `should_use_os_geolocation() const` (590, default `true`) — Haiku overrides to `false` so the engine routes to the
  provider installed in `main()` (replaces the removed `Settings::set_geolocation_enabled`).
- `create_platform_options`, `display_error_dialog`, `supports_private_browsing_windows`, `supports_clipboard_type`,
  `clipboard_text` (default arg), `set_clipboard_text`, `clipboard_item`, `insert_clipboard_item`,
  `resolve_external_url_handler`, `on_devtools_enabled`/`on_devtools_disabled` — all still present with compatible
  signatures (lines 467, 227, 481-489, 451, 602-603). No change.
- `settings().set_geolocation_enabled(...)` — **removed** (not in `Settings.h` nor `Application.h` at the tag). Call
  deleted from `main.cpp`; routing handled by `should_use_os_geolocation() == false`.

### FileDownloader (tag `Libraries/LibWebView/FileDownloader.h`)
- `FileDownloaderObserver::download_removed(u64)` → `download_removed(u64, IsPrivate)` (NEW line 172 takes
  `IsPrivate`; OLD took `u64` only). `.h`/`.cpp` updated.
- `download_added`/`download_updated(FileDownloader::Download const&)` unchanged.
- `struct Download` fields used all present at the tag (62-86): `id`, `url`, `destination` (LexicalPath), `status`,
  `downloaded_size`, `total_size`, `error`, `can_resume`, `bytes_per_second`, `progress()`, plus new `is_private`.
- `downloads()` (131), `status_is_active(DownloadStatus)` (51), `has_unresumable_downloads()` (115),
  `pause_active_downloads()` (125), `cancel_download(u64)` (121) — all present. `DownloadPresentation` (moved to
  `UI/Qt`) is **not** used by UI/Haiku (DownloadManager serializes `Download` itself).

### main.cpp entry points (tag `Libraries/LibWebView/Application.h`)
- `WEB_VIEW_APPLICATION` macro (983), `should_exit_after_profile_coordination()` (106), `browser_process()` (105),
  `browser_options()`, `execute()` — all present/compatible. Only the geolocation-enable line changed.

## HubConnection — reason it is a deferred scaffold, not a full port
`UI/Qt/HubConnection.{h,cpp}` is built on `Hub/HubClientEndpoint.h` + `Hub/HubServerEndpoint.h` (generated Hub IPC
endpoints) and a Hub executable (`hub_executable_path()`). `api-changes.md` §4 classifies the Hub as a NEW subsystem
that is **not required for `bin/Ladybird` to open and browse** and should be stubbed first. The Haiku Application
builds its stores without a Hub (base `initialize()` provides `profile()`/`settings()`), so no owned file references
the Hub. A faithful IPC-backed port depends on the Hub subsystem being built for Haiku arm64 — a core/build-group
concern. `HubConnection.{h,cpp}` is therefore a compile-safe, non-connecting scaffold (`the_if_connected()` returns
`nullptr`, no `<Hub/…>` includes); the full connection lands under #51-#58. See `chrome-session.md` request S3.

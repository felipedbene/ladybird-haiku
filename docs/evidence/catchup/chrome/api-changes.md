# UI/Haiku chrome rebase — LibWebView API change map

Work group **chrome** (epic #42, issue #48). Rebases the native Haiku chrome
(`UI/Haiku/`, `ladybird-haiku-ui.patch`, ~11.2k lines) and `ladybird-622.patch`
from upstream pin `90998c5d` (2026-10-04) to tag `2026.51.1` (`e73588885f`,
2026-12-17).

This file records every upstream API change the chrome has to absorb, with the
header or commit that proves it. "OLD" = the pin, "NEW" = the tag. Paths are
relative to an upstream Ladybird checkout.

## How the chrome is wired (unchanged)

- `UI/Haiku/` is `namespace Ladybird`. It builds `bin/Ladybird` with
  `-DENABLE_QT_UI=OFF -DENABLE_HAIKU_UI=ON`.
- The reference desktop chrome is `UI/Qt` at the same tag. Where upstream moved a
  class out of `LibWebView` into `UI/Qt`, the Haiku chrome re-homes the same
  UI-neutral class into `UI/Haiku`.

## 1. Classes moved OUT of LibWebView into the UI

Confirmed by `comm` of `Libraries/LibWebView/*.{h,cpp}` OLD vs NEW and by the
presence of the same files under `UI/Qt/` at the tag.

| Class | OLD location | NEW location (Qt) | Haiku impact |
|---|---|---|---|
| `BookmarkStore`, `BookmarkItem`, `BookmarkStoreObserver` | `LibWebView/BookmarkStore.{h,cpp}` | `UI/Qt/BookmarkStore.{h,cpp}` | `Bookmarks.{h,cpp}` |
| `SessionStore` | `LibWebView/SessionStore.{h,cpp}` | `UI/Qt/SessionStore.{h,cpp}` | `Application.cpp`, `WindowModel.cpp` |
| `SessionHistorySnapshotStorage` (+ encode/decode helpers) | `LibWebView/SessionHistorySnapshotStorage.{h,cpp}` | `UI/Qt/SessionHistorySnapshotStorage.{h,cpp}` | pulled in by `SessionStore` |
| `DownloadPresentation` | `LibWebView/DownloadPresentation.{h,cpp}` | `UI/Qt/DownloadPresentation.{h,cpp}` | **not used by UI/Haiku** (DownloadManager rolls its own) |
| `PlatformColors` | `LibWebView/PlatformColors.h` + `PlatformColorsMacOS.cpp` | `UI/Qt/PlatformColors.h` + `PlatformColorsMac.mm` | **not used by UI/Haiku** |

All moved classes are now `namespace Ladybird` in UI/Qt, which matches the Haiku
namespace, so re-homing is: copy the UI/Qt file, rewrite `#include <UI/Qt/…>`
to `#include <UI/Haiku/…>`. None of the three the Haiku chrome needs pull in any
Qt header (verified), so they compile unchanged under `UI/Haiku`.

**Done in this branch:** `UI/Haiku/{BookmarkStore,SessionStore,SessionHistorySnapshotStorage}.{h,cpp}`
re-homed from the NEW UI/Qt versions. `DownloadPresentation` and `PlatformColors`
deliberately not re-homed — UI/Haiku never referenced them.

### 1a. `BookmarkStore` signature changes (header-verified)

```
OLD  static BookmarkStore create(ByteString bookmarks_path);
NEW  static BookmarkStore create(ByteString bookmarks_path, WebView::FaviconStore&);

OLD  void add_bookmark(URL, Optional<String> title, Optional<String> favicon_hash, Optional<String const&> target_folder_id = {});
NEW  void add_bookmark(..., bool favicon_is_site_fallback = false);

OLD  void edit_bookmark(StringView id, URL, Optional<String> title);
NEW  void edit_bookmark(StringView id, URL, Optional<String> title, Optional<String> favicon_hash, bool favicon_is_site_fallback = false);

NEW  BookmarkItem::Bookmark gained bool favicon_is_site_fallback;
NEW  void update_favicon(page_url, favicon_hash, Optional<URL const&> icon_url, ReadonlySpan<URL> redirect_sources);
NEW  Optional<ByteBuffer> favicon_png(String const& favicon_hash) const;
NEW  HashTable<String> favicon_hashes() const;
NEW  BookmarkStoreObserver(BookmarkStore&);  // ctor now takes the store; add/remove via Badge
```

Consumer impact: `Bookmarks.cpp` must obtain a `WebView::FaviconStore&` (the
Application owns one — see `WebView::Application`) and pass it to `create`. The
`add_bookmark`/`edit_bookmark` extra params default, so existing call sites still
compile, but favicon plumbing is new behaviour to wire if we want parity with Qt.

### 1b. `SessionStore` is a different class now (header-verified)

The OLD store "persisted live windows and tabs plus a bounded recently-closed
stack" with a simple in-memory-plus-writethrough model. The NEW store is a
**LibDatabase-backed, event-sourced** store:

```
NEW  static ErrorOr<Database::MigrationOutcome> migrate_schema(Database::Database&, MigrationMode);
NEW  static ErrorOr<NonnullOwnPtr<SessionStore>> create(Database::Database&, SessionLaunchPolicy = None);
NEW  static NonnullOwnPtr<SessionStore> create();   // non-persistent
NEW  ErrorOr<SessionWindowId> window_opened();
NEW  ErrorOr<void> window_closing(WindowClosing);
NEW  void window_geometry_changed(SessionWindowId, SessionWindowGeometry);
NEW  ErrorOr<SessionTabId> tab_opened(TabOpened, Optional<ReopenedTab> = {});
NEW  void update_tab_state(TabStateUpdate);
NEW  ErrorOr<void> tab_closed(TabClosed);
NEW  void tab_moved(TabMoved); void tab_order_changed(TabOrderChanged);
NEW  ErrorOr<void> tab_pinned_changed(SessionTabId, bool);
NEW  Vector<RestoredSessionWindow> take_launch_plan();
NEW  Optional<WebView::SessionHistorySnapshot> load_tab_history(SessionTabId);
NEW  Vector<RecentlyClosedSessionUnit> recently_closed_units(size_t limit) const;
NEW  ErrorOr<Optional<ClosedSessionUnit>> take_most_recently_closed();
```

Consumer impact: `Application.cpp` and `WindowModel.cpp` can **not** be renamed
across — their SessionStore usage must be rewritten against this event model
(open/close/update/move events, `take_launch_plan()` for restore, a
`Database::Database` for the persistent variant). New ids `SessionWindowId`,
`SessionTabId` thread through. This is the biggest single consumer rewrite in the
chrome. It is also the feature surface of #55 (session restore / tab discarding).
New dependency: **LibDatabase** (SQLite) must be available to the Haiku build —
flag to wg:build/wg:processes (see port-status.md, cross-group request C1).

## 2. The Action/Menu data model was REMOVED

- Commit `f459ca4394` "LibWebView+UI/Qt: Move the Action and Menu classes into
  the UI" (2026-11-08) renamed `LibWebView/Menu.{h,cpp}` → `UI/Qt/Actions.{h,cpp}`.
- By the tag, there is **no `enum class ActionID`, no `WebView::Action`,
  no `WebView::Menu`, no `using MenuItem`, no `UI/Qt/Actions.h`** anywhere in the
  tree (`grep` of the whole checkout returns nothing). The abstract, observable,
  Hub-linked menu data model that `UI/Haiku/Tab.{h,cpp}` was built on is gone.
- UI/Qt now builds context menus **directly as native `QMenu`/`QAction`** from a
  new request struct, `WebView::ContextMenuRequest` (`LibWebView/ContextMenuRequest.h`),
  via `UI/Qt/ContextMenus.{h,cpp}`:
  ```
  QMenu& create_context_menu(WebContentView&, WebView::ContextMenuRequest const&);
  void   add_extension_menu_items(QMenu&, u64 view_id, Vector<WebView::ExtensionMenuItem> const&);
  ```

Consumer impact: `Tab.cpp`/`Tab.h` must drop `#include <LibWebView/Menu.h>`,
delete all `WebView::Menu`/`WebView::Action`/`WebView::Separator` use, and build
native Haiku `BPopUpMenu`/`BMenuItem` from a `WebView::ContextMenuRequest`.
`ContextMenuRequest` carries `kind` (Page/Link/Image/Media), `selected_text`,
`is_editable`, `link_navigation`, `navigation`, `image_*`, `media`,
`spelling_guesses`, `extension_menus`, and `widget_position`. This is a rewrite
of the Haiku context-menu construction, modelled on `UI/Qt/ContextMenus.cpp`.

## 3. `ViewImplementation.h` — 189 commits, +660 lines (923 → 1582)

### Callbacks the chrome wired that were REMOVED
| OLD callback | Status / replacement |
|---|---|
| `on_audio_play_state_changed` | removed; audio/now-playing moved to `MediaSessionCoordinator` / `NowPlayingInfo` (LibWebView, NEW) |
| `on_request_tooltip_override`, `on_stop_tooltip_override` | removed; tooltip override path reworked |
| `on_received_hovered_node_id` | removed |
| `on_handler_unavailable` | removed |

(The following names the grep flagged are **not** ViewImplementation callbacks
and are unaffected: `on_activation` is the removed `Menu::on_activation`;
`on_body/on_box/on_row/on_pitch/on_signature/on_thread/on_text/on_size/on_message`
are Haiku `BMessage`/audio/GeolocationProvider members, not LibWebView.)

### Notable NEW callbacks relevant to the chrome / unlocked features
`on_url`, `on_request_permission` / `on_cancel_permission_prompt` (#53),
`on_request_pin` / `on_pin` / `on_request_before_unload`,
`on_tab_indicator_change`, `on_preferred_size_change`, `on_close_select_dropdown`,
`on_request_date_picker`, `on_request_paste_confirmation` /
`on_cancel_paste_confirmation`, `on_show_validation_message`,
`on_request_screenshot`, `on_inspect_element_request`,
`on_finish_handling_mouse_event`, `on_compositor_layers_change`,
`on_content_blocking_change`, `on_request_passkey_choice` /
`on_dismiss_passkey_prompt` / `on_show_passkey_message` /
`on_request_security_key_prompt` (#52), accessibility tree callbacks (#58),
picture-in-picture (#56), notifications (#54).

The chrome keeps wiring the callbacks that still exist (most of the ~55 it set);
each surviving hook's signature must be re-checked against the NEW header before
it is assumed compatible. The removed ones above must be deleted or repointed.

### New paint / backing-store model (affects WebViewBridge, PageView, #622)
OLD `damage_since_last_raster()` is gone (it was never in LibWebView public
headers; the Haiku paint path consumed the compositor frame directly). NEW
LibWebView exposes an explicit backing-store/presentation model on
`ViewImplementation`:
```
void server_did_paint(Badge<WebContentPage>, i32 bitmap_id, Gfx::IntSize, Gfx::IntRect damage_rect, double dpr);
PageBackingStores const& backing_stores() const;
auto displayed_frame();                       // device_pixel_ratio etc.
void did_allocate_backing_stores(...); void did_add_backing_stores(...); void did_retire_backing_stores(...);
void install_backing_stores(Vector<i32>, Vector<Gfx::SharedImage>);
Function<void()> on_ready_to_paint;           // still present
virtual void did_accept_presented_backing_store(i32, Gfx::IntRect);
```
Header: `LibWebView/PageBackingStores.h` (NEW). `UI/Haiku/PresentSurface.h`,
`PageView.cpp` and `WebViewBridge.cpp` must present from the new backing store
and feed `damage_rect` into `DamageRefinement` (see §5).

## 4. New subsystems to wire (from UI/Qt at the tag)

| Subsystem | NEW header(s) | Qt reference | Haiku work |
|---|---|---|---|
| Hub connection (extensions, actions, menus link here) | — | `UI/Qt/HubConnection.{h,cpp}` | wire a Haiku `HubConnection` the same way |
| Permissions (#53) | `LibWebView/PermissionManager.{h,cpp}` | `UI/Qt/PermissionPromptPopover.*`, `SiteSettingsPopover.*` | `on_request_permission` → native prompt |
| Notifications (#54) | `LibWebView/NotificationManager.{h,cpp}`, `NotificationBackend.h` | `UI/Qt/NotificationBar.*` | Haiku `NotificationBackend` (BNotification) |
| Tab discarding (#55) | `LibWebView/TabDiscarder.{h,cpp}`, `DiscardBlockers.h` | `UI/Qt/BackgroundTabLoader.*` | wire with SessionStore |
| PageHost / page lifecycle | (ViewImplementation reorg) | `UI/Qt/PageCard.*`, `PageDialogs.*`, `PagePrompts.*` | re-point dialog/prompt hooks |

These are new capability surfaces (the "features unlocked" list in #42). They are
**not required for `bin/Ladybird` to open and browse**; the Done-when for #48 is
the browser opening and the #6/#7/#10–#15 evidence flows passing. They should be
stubbed to no-ops first (so the build links), then filled in under #51–#58.

## 5. `ladybird-622.patch` (damage tracking) — REBASE, do not drop

- `DamageRefinement.h` is pure, host-independent code (memcmp over 32-bit pixel
  buffers) that shrinks reported damage for the remote-desktop path. Upstream has
  **no equivalent** — it never added remote-desktop damage shrinking (`grep` of
  the tag for `DamageRefinement` / remote-desktop damage logic finds nothing).
  So the patch must be **rebased**, not dropped.
- Its hook points (`WebViewBridge.cpp`, `PageView.cpp`, `PresentSurface.h`) move
  onto the NEW backing-store model (§3): feed `server_did_paint`'s `damage_rect`
  and the `displayed_frame()` buffer into `DamageRefinement` at the point the
  Haiku window blits. `DamageRefinement.h` itself is unchanged.

## Verification method

Every row above was checked against the actual NEW headers in a worktree at
`e73588885f` (`comm` on directory listings for moved files; `grep` of the whole
checkout for removed symbols; reading each NEW header for signatures). No change
was inferred from the pin alone. Compile verification is Phase 2 (Haiku builder),
which is blocked until wg:core/#45 lands and the core tree tarball is staged at
`s3://haiku-graviton-668984504585-us-east-2/staging/ladybird-catchup/core/`.

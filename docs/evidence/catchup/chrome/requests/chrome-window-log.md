# chrome-window — upstream headers checked per file (pin 90998c5d → tag 2026.51.1 / e73588885f)

Sub-group **chrome-window** of work group **chrome** (epic #42, issue #48). Owns the plain UI/Haiku
files `BrowserWindow.{h,cpp}`, `WebViewBridge.{h,cpp}`, `PageView.{h,cpp}`, `PresentSurface.h`,
`Ladybird.rdef`, and the repo-root `ladybird-622.patch`.

No compiler was available (Phase 2 gate still closed: `catchup/core` has no M2 and no `WARM_AMI`
marker in S3 as of this work). Every change below was verified by reading the actual NEW header at
`e73588885f` in the blobless upstream checkout, with `UI/Qt` at the tag as the reference chrome.

Upstream checkout read: `/Users/benfelip/.kiro/crew/scratch/c5b16432/chrome/new` (= e73588885f, `git describe` = 2026.51.1).
OLD pin checkout for diffs: `.../chrome/old` (= 90998c5d).

## Headers / references read

- `Libraries/LibWebView/ViewImplementation.h` (NEW, 92 KB / 1582 lines) — full re-check of every callback and
  method the three owned engine-facing files touch.
- `Libraries/LibWebView/PageBackingStores.h` (NEW) — the new front-buffer / presentation model.
- `Libraries/LibWebView/Application.h`, `Settings.h` (NEW) — `settings()`, `new_tab_page_url()`,
  `set_clipboard_text()`, `toggle_devtools_enabled()`.
- `Libraries/LibWebCommon/Page/InputEvent.h` (NEW vs OLD diff) — `MouseEvent` / `KeyEvent` / `BrowserInputData`
  field layout and the new wheel-tick helper.
- `Libraries/LibWebCommon/Clipboard/SystemClipboard.h` (NEW) — `Web::Clipboard::PasteMode`.
- `Libraries/LibWebCommon/Page/ViewportIsFullscreen.h`, `PixelUnits.h` (NEW) — `ViewportIsFullscreen`,
  `DevicePixelRect`.
- `Libraries/LibGfx/{SharedImageBuffer.h,SharedImage.h,SystemTheme.h,Cursor.h,Bitmap.h}` (NEW) — paint/cursor/theme.
- `Libraries/LibWeb/Page/EventHandler.cpp` (NEW) — confirmed wheel scrolling keys off `wheel_delta_*`, not the
  new `wheel_tick_120ths_*`.
- `UI/Qt/WebContentView.{h,cpp}`, `UI/Qt/ApplicationActions.cpp`, `UI/Qt/RemoteView.h`,
  `UI/Qt/ContextMenus.cpp`, `UI/Qt/Application.{h,cpp}` (NEW) — reference for `current_paintable()` →
  `backing_stores().displayed_frame()`, `prepare_page_for_navigable`/`screen_rects()`, copy/cut/paste wiring.

## WebViewBridge.h / WebViewBridge.cpp

| OLD symbol used | NEW status (header line) | Action taken |
|---|---|---|
| `on_ready_to_paint` | present (ViewImplementation.h:747) | kept |
| `on_page_background_color_change` `Function<void(Gfx::Color)>` | present (:867) | kept (unchanged; 622 dedups it) |
| `on_cursor_change` `Function<void(Gfx::Cursor const&)>` | present (:768) | kept |
| `on_finish_handling_key_event` `Function<void(Web::KeyEvent const&)>` | present (:858) | kept |
| `on_link_hover` `Function<void(URL::URL const&)>` / `on_link_unhover` | present (:757/:758) | kept |
| `on_enter_tooltip_area` `Function<void(ByteString const&)>` / `on_leave_tooltip_area` | present (:770/:771) | kept |
| `on_request_tooltip_override` / `on_stop_tooltip_override` | **REMOVED** (grep: 0 hits NEW) | dropped; tooltips now flow only through enter/leave (engine `apply_tooltip()`) |
| `set_page_background_color_to_system_canvas(bool)` | present (:1045) | kept |
| `m_device_pixel_ratio` | present (:1140) | kept |
| `m_front_bitmap` / `m_has_usable_bitmap` / `last_painted_size` | **REMOVED** from the view | paint path moved to `backing_stores().displayed_frame()` (Frame: `shared_image_buffer`, `size`, `device_pixel_ratio`, `bitmap_id`), mirroring `UI/Qt` `current_paintable()` |
| `did_accept_presented_backing_store(i32, Gfx::IntRect)` virtual | present (:952) | kept (override unchanged) |
| `server_did_paint(...)` | present (:253), now takes extra `double device_pixel_ratio` | not called by this file (no change) |
| `prepare_page_for_tab(WebContentPage&)` virtual override | **now non-virtual wrapper** (:232); new virtual is `prepare_page_for_navigable` (:231) | override renamed to `prepare_page_for_navigable`; theme + window size pushed there |
| screen rects via `page.async_update_screen_rects(rects, 0)` | push is now `(rects, available_rects, main_screen_index)` (:1529); engine pulls from `screen_rects()` virtual (:967) | added `screen_rects()` override; base sends them |
| `initialize_tab(...)` | now returns `ErrorOr<void>` (:1050) | still called in `create()`; **see note** |
| `handle_resize()`, `page()`, `view_id()`, `find_view_by_id()`, `update_zoom()`, `viewport_size()`, `to_content/widget_position()` | all present (:1027/:207/:163/:1019/:931/:932/:933) | kept |
| `Web::BrowserInputData` / `Web::KeyEvent` (KeyData) | unchanged, still `LibWebCommon/Page/InputEvent.h` namespace `Web` | kept |

Note on `initialize_tab`: `create()` still calls `view->initialize_tab(VisibilityState::Hidden, traversable)`
and discards the result. `ErrorOr<void>` is `[[nodiscard]]`, so this will warn/err at build. **Left as-is in
this sub-group's pass** because `create()`'s exact error handling is shared chrome-wide; flagged to the chrome
integrator in `chrome-window.md` (R5) to wrap in `MUST(...)` or propagate, matching how `UI/Qt` and other
front ends handle it. This is the one spot the compiler must confirm.

## PageView.cpp / PageView.h

| OLD symbol used | NEW status | Action |
|---|---|---|
| `view.set_has_system_focus(bool)` | present (:325) | kept |
| `view.enqueue_input_event(Web::InputEvent)` | present (:419) | kept |
| `view.traverse_the_history_by_delta(int, ...)` | present (:369) | kept |
| `view.is_loading()` / `view.stop_loading()` | present (:356/:355) | kept |
| `view.zoom_in()` / `view.zoom_out()` | present (:392/:393) | kept |
| `view.selected_text()` (promise) | present (:510) | removed from the copy path (see below) |
| `view.cut_selected_text()` (promise) | **REMOVED** | replaced by `view.cut_selection()` (:631) |
| `view.paste_from_clipboard()` | now `paste_from_clipboard(Web::Clipboard::PasteMode)` (:632) | call with `PasteMode::AllMimeTypes` |
| `view.select_all()` | present (:517) | kept |
| B_COPY/B_CUT manual `insert_clipboard_entry` | engine-driven now | B_COPY → `copy_selection()` (:630), B_CUT → `cut_selection()` (:631); engine writes the system clipboard via `Application::insert_clipboard_item()` |
| `Web::MouseEvent { ...positional... }` | **two fields inserted** (`wheel_tick_120ths_x/y`) before `wheel_delta_precision` | rewritten with designated initializers; ticks computed via `Web::wheel_tick_120ths_from_pixel_delta()`; scrolling confirmed to key off `wheel_delta_*` in `EventHandler::handle_mousewheel` |
| `Web::KeyEvent { ...7 positional... }` | new fields are all **trailing** (after `browser_data`) with defaults | positional init still valid; left unchanged |
| `map_key_event`, `key_for_haiku_key_code`, `web_*_from_haiku` (KeyMapping) | Haiku-internal (chrome-menus owns KeyMapping) | unchanged; dependency flagged (R4) |

Added include: `<LibWebCommon/Clipboard/SystemClipboard.h>` (for `PasteMode`; not pulled transitively by
ViewImplementation.h).

## PresentSurface.h

Pure Haiku + Gfx types (`BBitmap`, `BCursor`, `BMessenger`, `Gfx::IntRect/IntSize`, `rgb_color`). No LibWebView
API surface. No change for the tag. (The 622 patch adds the scroll/damage-rects fields on top.)

## BrowserWindow.h / BrowserWindow.cpp

Window is `[W]`-only UI: holds no LibWebView pointer, posts closures to the Core thread. The 9 `WebView::`
references were each re-checked:

| Reference | NEW status | Action |
|---|---|---|
| `WebView::Application::settings().new_tab_page_url()` | `settings()` static (:103), `new_tab_page_url()` (Settings.h:322) | kept |
| `WebView::Application::the().set_clipboard_text(...)` | present (:483), default `ClipboardType` | removed from the edit-command copy/cut path (now engine-driven) |
| `tab.view().take_screenshot(WebView::ViewImplementation::ScreenshotType::Full)` | enum + method present (:715/:719) | kept |
| `WebView::Application::the().toggle_devtools_enabled()` | present (:537) | kept |
| `WebView::IsPrivate::Yes` | present | kept |
| `tab.view().set_is_fullscreen(Web::ViewportIsFullscreen::Yes/No)` | present (:618) | already correct-typed; kept |
| `tab.view().{reset_zoom,zoom_level,zoom_in,zoom_out,select_all}()` | all present (:395/:396/:392/:393/:517) | kept |

Edit-command clipboard (`route_edit_command`): `cut_selected_text()` is gone and `paste_from_clipboard()`
took an argument, so B_COPY→`copy_selection()`, B_CUT→`cut_selection()`, B_PASTE→
`paste_from_clipboard(PasteMode::AllMimeTypes)`, B_SELECT_ALL unchanged. Added
`<LibWebCommon/Clipboard/SystemClipboard.h>`.

Native menu bar: BrowserWindow already builds `BMenuBar`/`BMenu`/`BPopUpMenu` natively (Haiku Interface Kit
headers, not `WebView::Menu`). The removed `WebView::Action`/`WebView::Menu` data model never reached this
file; the context-menu rebuild is in `Tab.cpp` (chrome-menus). No change needed here for that.

## Ladybird.rdef

App signature, flags, version (`internal = 3`), file types, HVIF icon. No upstream LibWebView coupling; no
change for the API rebase. The recipe revision bump is the coordinator's Step 7, not this file.

## ladybird-622.patch

Rebased (not dropped), per api-changes.md §5. `DamageRefinement.h` is host-independent and carried forward
unchanged. The hook points sit on the new paint path: the patch's `present_front_bitmap()` body consumes the
`bitmap` / `size` / `destination` locals, which the ported guard now derives from
`backing_stores().displayed_frame()` instead of `m_front_bitmap`. Regenerated against the ported base; verified
`git apply --check` applies cleanly.

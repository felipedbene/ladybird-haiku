# chrome-menus — per-file port log and header-check record

Sub-group **chrome-menus** (issue #48). Target tag `2026.51.1` (`e73588885f`). No Haiku compiler was available
(the `core/WARM_AMI` marker is not yet in S3, so core has not reached M2), so every change was verified by reading
the actual NEW headers in the upstream checkout at the tag. Reference desktop chrome: `UI/Qt` at the same tag.

Upstream checkout read: `$SCRATCH/chrome/new` (`e73588885f`, verified `git describe` = `2026.51.1`).
Headers are under `Libraries/…`; Qt reference under `UI/Qt/…`.

## Files CHANGED

### Tab.{h,cpp} — large rewrite (context menus + API drift)
Headers/sources read to verify every symbol:
- `Libraries/LibWebView/ViewImplementation.h` — full callback list (lines 741–877) and method signatures.
- `Libraries/LibWebView/ViewImplementation.cpp` — invocation guards for new callbacks (see "unset = safe" below),
  `did_request_date_picker`, `did_close_select_dropdown`, `settle_permission_prompt`, `settle_paste_confirmation`.
- `Libraries/LibWebView/ContextMenuRequest.h` — `ContextMenuRequest`, `ContextMenuKind` (Page/Link/Image/Media),
  `ContextMenuMediaAction`, `ExtensionMenu`.
- `UI/Qt/ContextMenus.cpp` — the reference menu construction this port mirrors.
- `Libraries/LibWebView/TabIndicators.h` — `enum class TabIndicator { PlayingAudio, UsingLocation,
  UsingMicrophone, UsingCamera }`.
- `Libraries/LibWebCommon/WebView/Debugger.h` — `DebuggerValue` { `DebuggerValueType type`, `bool boolean_value`,
  `double number_value`, `Utf16String text`, `u64 object_id`, `String object_class`, `JsonValue grip_fields` }.
- `Libraries/LibWebView/URL.h` — `classify_user_input` → `ClassifiedUserInput { UserInputClassification
  classification; Optional<URL::URL> url; }`; `UserInputClassification { Search, InternalURL, ExternalURL }`;
  `url_from_text`, `url_type`, `URLType`, `url_text_to_copy`.
- `Libraries/LibWebCommon/Page/MediaContextMenu.h` — media field names.
- `Libraries/LibWebCommon/Clipboard/SystemClipboard.h` — `Web::Clipboard::PasteMode { AllMimeTypes, PlainTextOnly }`.
- `Libraries/LibWebCommon/HTML/{PreparedNavigationDescriptor,ActivateTab}.h` — `PreparedNavigationDescriptor.url`,
  `ActivateTab { Yes, No }`.

Changes applied:
1. **Context menus (#12).** Deleted `#include <LibWebView/Menu.h>` and all `WebView::Menu`/`Action`/`Separator`
   use (the five persistent menus `page/link/selected_text_link/image/media_context_menu()`, `install_context_menu`,
   `serialize_menu_level`, `activate_menu_level`, the `NavigationActionObserver` built on `WebView::Action::Observer`).
   Replaced with `handle_context_menu_request(WebView::ContextMenuRequest const&)` that builds a native BPopUpMenu
   model (page / selected-text-link / link / image / media) modelled on `UI/Qt/ContextMenus.cpp`, recording one
   action closure per item in `m_context_menu_actions`. The BMessage wire format
   (`kMsgShowContextMenu`/`kMsgContextMenuAction`) is unchanged, so `BrowserWindow` is untouched. Set via the new
   `m_view->on_context_menu_request` hook (chrome-menus request **R1**).
   - Not ported (additive, follow-ups): "Search for <text>", dictionary "Look Up", copy-link-to-text-fragment,
     extension menu items (#51).
2. **Callback signature drift re-checked, every wired hook:**
   - `on_favicon_change` now `(Optional<Gfx::Bitmap const&>, Optional<URL::URL const&> icon_url)` — added 2nd param.
   - `on_request_select_dropdown` now `(u64 request_id, Gfx::IntPoint, i32 minimum_width, float item_font_size,
     Vector<SelectItem>)` — stash `request_id`; `item_font_size` unused (Haiku draws in the system font).
   - `select_dropdown_closed` now `(u64 request_id, Optional<u32>)` — thread the stashed id; public Tab signature
     kept 1-arg so the window reply is unchanged.
   - `on_received_js_console_result` now delivers `WebView::DebuggerValue` (was `JsonValue`) — flattened to a
     display string by type (`debugger_value_to_display_string`).
   - `on_audio_play_state_changed` REMOVED → replaced by `on_tab_indicator_change(TabIndicator, bool)`, tracking
     `PlayingAudio` into `m_audio_playing`; `publish_audio_state()` reads it (view no longer exposes
     `audio_play_state()`); mute still from `page_mute_state()`.
   - Navigation `WebView::Action` REMOVED → `go_back`/`go_forward`/`publish_navigation_state` use
     `can_navigate_back()`/`can_navigate_forward()` + `traverse_the_history_by_delta(±1)`; nav state republished on
     `on_loading_state_change`.
   - `session_history_traversal_menu_items` → `session_history_traversal_items`; `SessionHistoryTraversalItem` lost
     its `title` (now `{ i32 step; URL::URL url; }`) — history menu labels with the URL.
   - `find_in_page_end()` now exists on the view — used instead of the empty-query workaround.
   - `prepare_for_immediate_close()` now returns `void` — call it, then `definitely_close_tab(m_id)` (request **R4**).
   - All other wired hooks confirmed unchanged: `on_title_change`, `on_url_change`, `on_load_start`,
     `on_activate_tab`, `on_close`, `on_fullscreen_window`, `on_exit_fullscreen_window`, `on_new_web_view`,
     `on_browser_history_traversal_complete`, `on_request_alert/confirm/prompt/set_prompt_text/accept_dialog/
     dismiss_dialog`, `on_request_file_picker`, `on_request_color_picker`, `on_web_content_crashed`,
     `on_crash_overlay_state_change`, `on_find_in_page`, `on_console_message`, `on_theme_color_change`,
     `on_request_external_url_confirmation`.
3. **New feature callbacks left UNSET deliberately (safe no-op).** Verified in `ViewImplementation.cpp` that each
   new prompt is invoked under an `if (!on_x) { <safe default>; return; }` guard:
   `on_request_permission` → `settle_permission_prompt(Cancelled)`; `on_request_paste_confirmation` →
   `settle_paste_confirmation(false)`; `on_request_date_picker` → `async_date_picker_closed({})`;
   `on_close_select_dropdown` is a plain notification (and Haiku's `<select>` is a modal `BPopUpMenu::Go()`, which a
   core-thread close cannot interrupt). So leaving these — and the passkey/WebAuthn (`on_request_pin`,
   `on_request_passkey_choice`, `on_request_security_key_prompt`, `on_show_passkey_message`,
   `on_dismiss_passkey_prompt`), PiP, notification and `on_request_before_unload` hooks — unset IS the required safe
   no-op; the engine self-settles. Writing stubs that merely re-create the engine's default would add
   un-compiler-checkable surface for no behaviour change. Native date picker (Dialogs) and a non-modal select-close
   are scoped as follow-ups (#55/#57).

## Files UNCHANGED — verified no API drift (no edit needed)

- **TabStrip.{h,cpp}** — pure BView/BMessage; no LibWeb* include. Renders the tab strip from the BMessages Tab
  sends (`kMsgTabAudio` etc.), which are unchanged. Nothing to port.
- **Dialogs.{h,cpp}** — pure Haiku dialog widgets (BAlert/BFilePanel/color picker); no LibWeb* API. The new
  `on_request_date_picker`/select-dropdown-close hooks are view callbacks wired in Tab (left unset per §3 above); a
  native date-picker widget here is a follow-up, so Dialogs is unchanged this pass.
- **CrashOverlay.{h,cpp}** — pure BView; only comments mention ViewImplementation. Unchanged.
- **GeolocationProviderHaiku.{h,cpp}** — checked `Libraries/LibCore/GeolocationProvider.h`: the 4 pure virtuals
  (`request_current_position`, `cancel_current_position_request`, `start_watching_position`,
  `stop_watching_position`) and their signatures are unchanged; `authorization()` is non-pure (default). The Haiku
  override set matches exactly. Unchanged.
- **KeyMapping.{h,cpp}** — checked `Libraries/LibWebCommon/UIEvents/KeyCode.h` (macro-generated `Key_*` enum,
  `ENUMERATE_KEY_CODES`) and `MouseButton.h` (`enum MouseButton { None, Primary, Secondary, Middle, Backward,
  Forward }`): every symbol KeyMapping uses still exists. Unchanged.
- **FindBar.{h,cpp}**, **SuggestionWindow.{h,cpp}**, **SecurityButton.{h,cpp}**, **LoadProgressView.{h,cpp}**,
  **ConsoleWindow.{h,cpp}** — pure BView/BMessage; no LibWeb* include; driven entirely by BMessages from the Core
  side. Unchanged.
- **DevToolsMessages.h** — Haiku message constants only. Unchanged.

## Compile status
Not compiled (no Haiku toolchain this phase). Verified by header reading + brace/paren/bracket balance on the
edited files. Phase-2 on-box `-fsyntax-only` is blocked until core records M2 + the warm AMI; the only expected
unresolved symbols at that point are the chrome-window additions in `chrome-menus.md` (R1 `on_context_menu_request`
/ `did_request_context_menu`, R2 `load_from_user_input`).

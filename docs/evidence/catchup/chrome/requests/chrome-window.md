# chrome-window — requests to other sub-groups / integrator

Sub-group **chrome-window** (issue #48). Owns `BrowserWindow.{h,cpp}`, `WebViewBridge.{h,cpp}`,
`PageView.{h,cpp}`, `PresentSurface.h`, `Ladybird.rdef`, `ladybird-622.patch`. The items below are in
files this sub-group does **not** own; written here as exact asks instead of edited.

## R1 → chrome-session (owns `Application.{h,cpp}`): clipboard is now engine-driven

B_COPY/B_CUT no longer pull the selection and write the clipboard in the chrome. `copy_selection()` /
`cut_selection()` drive the engine, which writes the system clipboard through the Application's clipboard
virtuals. The Haiku `Application` already overrides `clipboard_item()` and `insert_clipboard_item()`
(BClipboard), and `set_clipboard_text()`. **Confirm these still satisfy the NEW virtuals** on
`WebView::ViewImplementation`/`Application` at the tag, in particular:

- `virtual Web::Clipboard::SystemClipboardItem clipboard_item() const;`
- `virtual void insert_clipboard_item(Web::Clipboard::SystemClipboardItem);`
- `virtual void read_clipboard_item(Function<void(Web::Clipboard::SystemClipboardItem)>) const;`  ← **new at the tag; verify Application overrides it**, else async clipboard reads (paste from JS `navigator.clipboard`) fall back to the base in-process clipboard.

If `read_clipboard_item` is not overridden, paste from the page still works (`paste_from_clipboard` is a
separate path), but async Clipboard API reads will not see the Haiku system clipboard.

## R2 → chrome-menus (owns `Tab.{h,cpp}`): drop `on_audio_play_state_changed`

`Tab.cpp:110` wires `m_view->on_audio_play_state_changed = ...`. That callback is **removed** from
`ViewImplementation.h` at the tag (now-playing moved to `MediaSessionCoordinator` / `NowPlayingInfo` in
LibWebView; see api-changes.md §3 and C3 to wg:audio-media). Remove the wiring, and if the tab should still
show a playing/muted indicator, take the replacement signal from audio-media (#46).

## R3 → chrome-menus (owns `Tab.{h,cpp}`) and chrome-session (owns `WindowModel.{h,cpp}`): feature-hook stubs

The #48 brief asked chrome-window to "stub new feature hooks for #51–#58 to safe no-ops". None are wired in
chrome-window's files — the feature `on_request_*` callbacks are set where the per-tab view is wired
(`Tab.cpp`) and where window-level engine updates land (`WindowModel.cpp`). The new callbacks are all optional
`Function<>` (default null; the engine guards each with `if (on_x)`), so **the tree links with them unset** —
no stub is strictly required to build. Stub to no-ops only where a feature issue (#51–#58) needs a visible
placeholder. Removed callbacks that must be deleted if wired: `on_audio_play_state_changed` (R2),
`on_request_tooltip_override`, `on_stop_tooltip_override` (handled here, in WebViewBridge),
`on_received_hovered_node_id`, `on_handler_unavailable`.

## R4 → chrome-menus (owns `KeyMapping.{h,cpp}`): keep the KeyMapping API stable

`PageView.cpp` depends on `map_key_event(bool, int32 key, int32 raw_char, uint32 modifiers, char const* bytes,
int32 num_bytes)`, `key_for_haiku_key_code(int32)` (returns `{ key, is_keypad }`), `web_buttons_from_haiku`,
`web_button_from_changed_bits`, `web_modifiers_from_haiku`. These are Haiku-internal and should not need the
rebase, but if you change any signature, flag it — PageView codes against the names above.

## R5 → chrome integrator: `initialize_tab` return value

`WebViewBridge::create()` calls `view->initialize_tab(VisibilityState::Hidden, traversable)` and discards the
result. At the tag `initialize_tab` returns `[[nodiscard]] ErrorOr<void>`. Decide the chrome-wide convention
(`MUST(...)` vs propagate an `ErrorOr<NonnullOwnPtr<WebViewBridge>>` out of `create()`) and apply it; left
untouched here to avoid diverging from how the other front ends and `main.cpp` handle construction errors.

## R6 → chrome integrator: CMake `SOURCES`

No new source files are introduced by chrome-window (`DamageRefinement.h` is a header added by
`ladybird-622.patch`, already handled by the 622 flow). Nothing to add to `UI/Haiku/CMakeLists.txt` from this
sub-group beyond what the re-homed stores (port-status.md) already require.

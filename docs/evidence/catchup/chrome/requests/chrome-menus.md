# chrome-menus → cross-group requests

Sub-group **chrome-menus** (issue #48) ports the plain UI/Haiku files it owns to upstream tag
`2026.51.1` (`e73588885f`). These are the changes it needs in **other sub-groups' files**. chrome-menus
codes against the exact names below and does not edit those files.

## To chrome-window (WebViewBridge.{h,cpp}) — REQUIRED, hard build dependency

### R1. Deliver the context-menu request to the tab
Upstream removed the observable `WebView::Menu`/`WebView::Action` model (commit `f459ca4394`). The engine now
reports a populated `WebView::ContextMenuRequest` through the virtual
`ViewImplementation::did_request_context_menu(ContextMenuRequest)` (default empty body). `WebViewBridge` must
override it and forward to a hook the tab sets. `Tab::install_view_callbacks()` assigns
`m_view->on_context_menu_request`.

Add to `WebViewBridge.h` (include `<LibWebView/ContextMenuRequest.h>`):
```cpp
public:
    // Set by the owning Tab. Fires on the Core thread with the engine's populated context-menu request.
    Function<void(WebView::ContextMenuRequest)> on_context_menu_request;

private: // or protected, matching the other did_* overrides
    virtual void did_request_context_menu(WebView::ContextMenuRequest request) override;
```
Add to `WebViewBridge.cpp`:
```cpp
void WebViewBridge::did_request_context_menu(WebView::ContextMenuRequest request)
{
    if (on_context_menu_request)
        on_context_menu_request(move(request));
}
```

### R2. Provide `load_from_user_input` on WebViewBridge
At the pin this lived on `WebView::ViewImplementation`; at the tag it was moved into the per-UI view
(cf. `UI/Qt/RemoteView::load_from_user_input`). `Tab::navigate_from_user_input()` still calls
`m_view->load_from_user_input(input)`. Add to `WebViewBridge`:
```cpp
void load_from_user_input(StringView input);
```
Implement it like `RemoteView::load_from_user_input(StringView)`: classify/sanitize the text with
`WebView::sanitize_url(input, <configured search engine>)` and `WebView::classify_user_input(input)`, then
`load_from_browser_ui(url)` for a URL, build the search URL for a search, and route an external-scheme URL to the
external-URL path. (The `(StringView, Optional<URL::URL> fallback_url)` overload is optional; Tab only needs the
single-argument form.) Without this, navigating from the location bar does not compile.

### R3. Remove WebViewBridge accessors that wrapped removed engine API (informational)
Tab no longer calls these, and they no longer exist on `ViewImplementation` at the tag, so WebViewBridge must drop
them for its own compile:
- `page_context_menu()`, `link_context_menu()`, `selected_text_link_context_menu()`, `image_context_menu()`,
  `media_context_menu()` — returned `WebView::Menu&` (the Menu/Action model is gone).
- `navigate_back_action()`, `navigate_forward_action()` — returned `WebView::Action&` (the Action model is gone).
  Tab now uses `can_navigate_back()`/`can_navigate_forward()` + `traverse_the_history_by_delta(±1)`, all still on
  `ViewImplementation`.

## To chrome-session (WindowModel) — informational, already compatible

### R4. Immediate-close path
`ViewImplementation::prepare_for_immediate_close()` now returns `void` (it used to return a `Function<void()>`
close continuation). Tab's immediate-close path now calls:
```cpp
m_view->prepare_for_immediate_close();
m_model.definitely_close_tab(m_id);
```
The existing `WindowModel::definitely_close_tab(u64 tab_id, Function<void()> close = {})` signature already supports
the 1-argument call (the `close` continuation is no longer produced by Tab). No change required.

## No new message constants required
The native context-menu wire protocol is unchanged: `handle_context_menu_request()` still emits
`kMsgShowContextMenu` with the same `"menu"` item tree (item kind `0`, separator kind `2`, each actionable item
carrying `index`/`label`/`enabled`/`checkable`/`checked`) that `BrowserWindow::populate_context_menu` already
consumes, and selection still returns via `kMsgContextMenuAction` → `Tab::activate_context_menu_action`. The
`ContextMenuKind` echoed in the message is now the 4-value `WebView::ContextMenuKind` cast to int; the window only
echoes it back and `activate_context_menu_action` ignores it, so `Messages.h`'s `ContextMenuKind` needs no change
for correctness (it may be trimmed to match for tidiness, chrome-session's call).

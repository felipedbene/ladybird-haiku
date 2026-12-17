# Issue #7 — History window and back/forward session-history menus

Captured on a native Graviton Haiku builder (c9g.8xlarge, builder AMI
`ami-08d98825dd913c94c`, Ladybird upstream `90998c5d`) by building `bin/Ladybird`
from the `p1/history` branch, launching it onto the app_server remote desktop
(`TARGET_SCREEN=10900`) and capturing/driving it with `rdcapture.py`.

Test history: four local pages `file:///boot/home/h{1,2,3,4}.html`, each a distinct
coloured "PAGE N" with title "History Test N", visited in order in a single tab.

| File | What it shows |
|------|---------------|
| `01-four-pages.png` | PAGE 4 loaded after visiting all four pages. Back enabled, Forward disabled (newest entry). |
| `02-history-window.png` | `Cmd+Y` (`kMsgCmdShowHistory`) opened `about:history` in a new tab. The LibWebView HistoryUI lists all four visited pages with title, URL, time and visit count — "4 entries loaded". |
| `03-back-menu.png` | Right-click (or press-and-hold) on the Back button drops a `BPopUpMenu` of the tab's session history: History Test 3 / History Test 2 / History Test 1 / about:welcome, newest first, labelled by page title. |
| `04-picked-entry.png` | After selecting "History Test 1" from that menu, the tab traversed three steps back to PAGE 1. Forward is now enabled, confirming the traversal and the refreshed navigation state. |

## Implementation summary

- **History window**: `kMsgCmdShowHistory` (`Cmd+Y`) is handled in
  `BrowserWindow::MessageReceived`, which posts `WindowModel::show_history()` to the
  Core thread. That reuses an open `about:history` tab if present, otherwise opens a
  new one — the same path `WebView::Application` takes for this command
  (`Application.cpp:2592-2593`). The native list was not needed because LibWebView
  already ships the `about:history` WebUI (`Libraries/LibWebView/WebUI/HistoryUI.cpp`,
  registered in `WebUI.cpp`).
- **Back/forward menus**: the Back and Forward toolbar buttons are a `NavButton`
  (a `BButton` subclass). A plain click still navigates; a right-click, or a primary
  press held past 0.45 s, posts `kMsgNavMenuRequest` to the window. The window asks
  the current `Tab` (Core thread) to build the list from
  `ViewImplementation::session_history_traversal_menu_items(direction)`, which arrives
  back as `kMsgHistoryMenu` and is shown as a `BPopUpMenu`. A chosen item calls
  `ViewImplementation::traverse_the_history_to_step(step)`. This mirrors the Qt
  reference in `UI/Qt/Menu.cpp`.
- `Tab` now also wires `on_browser_history_traversal_complete` to republish the full
  chrome state, so a multi-step traversal updates the toolbar (as in `UI/Qt/Tab.cpp:826`).

All thread rules are preserved: `BrowserWindow`/`NavButton` hold no engine pointer and
only exchange `BMessage`s; the history list is built on the Core thread and the menu is
shown on the window thread.

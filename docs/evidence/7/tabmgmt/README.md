# Tab management (#7) — evidence

Native Haiku chrome, captured on a Graviton builder via the app_server remote
desktop (`TARGET_SCREEN=10900`). Window launched with five tabs: `Welcome`,
`alpha`, `bravo`, `charlie`, `delta`.

| File | Feature | What it shows |
|---|---|---|
| `01-initial-order.png` | baseline | Five tabs in order: Welcome, alpha, bravo, charlie, delta. |
| `05-drag-reorder-after.png` | drag-to-reorder | After dragging `delta` left, order is Welcome, alpha, **delta**, bravo, charlie. Compare against `01-initial-order.png`. |
| `02-tab-context-menu.png` | per-tab context menu | Right-click on `alpha`: Reload, Duplicate, Pin Tab, Tab Group ▸, Close Tab, Close Other Tabs, Close Tabs to the Right, Move Tab to New Window. |
| `03-pinned-tab.png` | pinned tab | `alpha` pinned via the menu: it becomes a compact tab at the far left with no close box (not closable by an accidental click). |
| `04-tab-group.png` | tab group | `bravo` put in a new group via Tab Group ▸ New Group: it draws a coloured group bar along its top edge. |
| `06a-tab-closed.png` | close | `delta` closed (four tabs remain). |
| `06b-reopen-closed-tab.png` | reopen-closed-tab | `Cmd+Shift+T` (`kMsgCmdReopenClosedTab`): `delta` is reopened as the active tab, its page reloaded. |

## Implementation

The tab model and ordering live in `UI/Haiku/TabStrip` (window thread): per-tab
`pinned` flag and `group_id`, a `Group` list (name, colour, collapsed), drag
hit-testing in `MouseDown`/`MouseMoved`/`MouseUp`, and a pinned-run invariant.
Mouse handling raises the per-tab context menu by posting `kMsgShowTabMenu` to
`BrowserWindow`, which builds the `BPopUpMenu` and dispatches actions:
pin/group/order are window-side `TabStrip` operations; reload, duplicate, close,
and move-to-new-window are posted to the Core thread (`WindowModel`/`Tab`).
`BrowserWindow` keeps a per-window stack of recently closed tab URLs and pops it
for `kMsgCmdReopenClosedTab`.

The `tabstrip` track owns favicon/indicator/'+'-button drawing; only the
pinned-compact and group-bar visuals are drawn here.

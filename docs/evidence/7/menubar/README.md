# Issue #7 (P1) — Application menu bar and zoom controls

Native `BMenuBar` added to `BrowserWindow`, plus engine-backed page zoom with a
toolbar indicator. Captured on a native Haiku (DeBeOS) Graviton build of
`bin/Ladybird`, driven over the remote app_server desktop (`TARGET_SCREEN=10900`).

| # | File | What it shows |
|---|------|---------------|
| 01 | 01-menubar-idle.png | Menu bar (File / Edit / View / History / Bookmarks / Go / Help) above the tab strip and toolbar |
| 02 | 02-menu-file.png | File: New Tab (T), New Window (N), New Private Window (Shift+N), Open Location (L), Close Tab (W), Print, Quit |
| 03 | 03-menu-edit.png | Edit: Cut (X), Copy (C), Paste (V), Select All (A), Find in Page (F), Find Next (G), Find Previous (Shift+G), Settings |
| 04 | 04-menu-view.png | View: Zoom In (+), Zoom Out (-), Reset Zoom (0), View Source (U), Developer Tools (Opt+I), JavaScript Console (Opt+J), Downloads (J) |
| 05 | 05-menu-history.png | History: Show All History (Y), Reopen Closed Tab (Shift+T) |
| 06 | 06-menu-bookmarks.png | Bookmarks: Add Bookmark (D), Show Bookmarks, Show Bookmarks Bar (Shift+B) |
| 07 | 07-menu-go.png | Go: Back (Shift+Left), Forward (Shift+Right), Reload (R), Site Information |
| 08 | 08-menu-help.png | Help: About Ladybird |
| 09 | 09-zoom-in-130.png | Command+= x3: page enlarged, toolbar indicator reads "130%" |
| 10 | 10-zoom-out-70.png | Command+- from 100%: page reduced, indicator reads "70%" |
| 11 | 11-zoom-reset-100.png | Command+0: page back to 100%, indicator hidden |
| 12 | 12-new-window.png | Command+N opened a second independent window ("New Tab - Ladybird") |

Every `kMsgCmd*` code from `UI/Haiku/Messages.h` is wired into a menu item with its
shortcut; the shared-command `AddShortcut` block was removed from the `BrowserWindow`
constructor (the menu items own those shortcuts). New Window, About, and
Zoom In/Out/Reset are handled in this track; the remaining `kMsgCmd*` items send
their code for the feature tracks that own them.

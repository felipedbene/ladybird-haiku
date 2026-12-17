<!-- Copyright (c) 2026 Amazon.com and Affiliates. -->
<!-- SPDX-License-Identifier: CC-BY-4.0 -->

# Bookmarks (issue #7 P1) — native-UI evidence

Captured on a Graviton Haiku builder (c9g.8xlarge, canonical AMI), rendering to the box's remote
app_server desktop (`TARGET_SCREEN=10900`) and captured with `rdcapture.py`. The store is
LibWebView's `BookmarkStore`, persisted to `config/settings/Ladybird/Profiles/default/Bookmarks.json`.

| Shot | Shows |
|---|---|
| `01_bar_default.png` | Bookmarks bar under the toolbar on first launch, populated from the freshly-created default `Bookmarks.json` (Ladybird / Ladybird GitHub / Ladybird Discord). |
| `02_add_dialog.png` | Cmd+D opens the add dialog (Name + URL fields, OK/Cancel), prefilled from the current tab. |
| `03_bar_added.png` | Bar after adding three bookmarks (Alpha, Bravo, Charlie) — six buttons. |
| `04_manage.png` | Manage Bookmarks window: every item with title + URL, and Open / Rename / Delete / Close. |
| `05_after_rename_delete.png` | After renaming Alpha → Alpha-RENAMED and deleting Bravo; the bar and the manage list both refresh. |
| `06_bar_toggled_off.png` / `06b_bar_on_again.png` | Cmd+Shift+B hides, then shows, the bar. |
| `07_relaunch_persist.png` | After killing and relaunching Ladybird: the bar still shows Alpha-RENAMED and Charlie, and Bravo stays deleted — the store persisted across restart. |

`Bookmarks.json` before and after the rename/delete was dumped in the verification run and matches the
screenshots: three default bookmarks plus Alpha/Bravo/Charlie, then Alpha retitled and Bravo removed.

## How the commands are driven

`kMsgCmdAddBookmark` (Cmd+D) and `kMsgCmdToggleBookmarksBar` (Cmd+Shift+B) are wired to keyboard
shortcuts in `p1-base`; `kMsgCmdShowBookmarks` has no shortcut in this standalone build (the menu bar
track owns it), so the manage window and the add/edit/remove confirm messages were posted to the running
`BrowserWindow` with a small `BMessenger` helper that sends the exact BMessages the real add dialog and
manage window send. The dialog, bar, and manage window themselves are the shipped UI.

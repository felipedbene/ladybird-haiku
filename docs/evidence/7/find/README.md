# Issue #7 — Find in page (P1) evidence

Captured on a native Graviton Haiku builder (c9g.8xlarge, canonical AMI
`ami-08d98825dd913c94c`, Ladybird upstream `90998c5d` + the recipe patch stack +
this change) by driving the built `bin/Ladybird` on the box's remote app_server
desktop (`TARGET_SCREEN=10900`) and capturing frames with the project
`rdcapture.py` remote-desktop client. Keyboard chords (Command+F, Enter,
Shift+Enter, Escape) and button clicks were sent over the RemoteDesktop input
protocol.

Test page `findtest.html` repeats the token `pattern` 11 times, one of them
capitalised (`Pattern`): 11 case-insensitive matches, 10 case-sensitive.

| File | State |
|------|-------|
| `00-baseline.png` | Window on launch; the first tab is the background `about:welcome` tab. |
| `01-page.png` | The `Find in page test` tab activated; the test page is shown. No find bar. |
| `02-find-1of11.png` | Command+F opens the find bar below the toolbar. Query `pattern`, count `1 of 11`, the first match highlighted in the page. |
| `03-next-2of11.png` | After Next: count `2 of 11`, highlight advanced to the second match. |
| `04-next-3of11.png` | After Next again: count `3 of 11`, highlight on the third match. |
| `05-prev-2of11.png` | After Previous: count `2 of 11`, highlight stepped back. |
| `06-nomatch.png` | Query replaced with `zqxwz`: label reads `No matches`, Previous/Next disabled, no highlight. |
| `07-closed.png` | After Escape: the find bar is gone and the match highlight is cleared. |
| `08-matchcase-1of10.png` | Query `pattern` with Match case enabled: count drops to `1 of 10`, excluding the capitalised `Pattern`. |

The bar is a window-thread `BView` (`UI/Haiku/FindBar.{h,cpp}`); each edit posts
a message to `BrowserWindow`, which drives the current tab's `WebViewBridge`
(`find_in_page` / `find_in_page_next_match` / `find_in_page_previous_match`) on
the Core thread. Match counts arrive on `on_find_in_page` and are forwarded to
the bar as `kMsgFindResult`. This engine revision has no `find_in_page_end`; the
bar clears the highlight by issuing an empty-string `find_in_page`, which LibWeb
`Page::find_in_page` resolves through its `clear_selection()` path. Query, Match
case and the last match counts are held per tab, so switching tabs restores each
tab's own find state.

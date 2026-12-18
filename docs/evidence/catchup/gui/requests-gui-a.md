# Requests to the chrome group (#48) from gui-a — 2026.51.1 evidence re-run

These are the fixes the GUI evidence re-run surfaced. They live in
`UI/Haiku` (`recipe/patches/ladybird-haiku-ui.patch`), which gui-a does not
edit. Line numbers below are offsets inside that patch at the head of
`catchup/2026.51.1`.

## R1 (FAIL, blocking) — location field never shows the loaded URL

Observed: after every programmatic navigation (`file://` pages, `about:welcome`,
`about:newtab`, `about:history`) the location field stays `about:blank`. It does
update when the user types into it (Cmd+L shows the typed text), and the tab
label / window title DO update (so `on_title_change` fires). So the engine→chrome
path that refreshes the URL bar is the one not firing.

Wiring today:
- patch 13870: `m_view->on_url_change = [this](URL::URL const&) { publish_url(); publish_title(); };`
- `publish_url()` posts to `BrowserWindow`, which calls `m_location->SetText(url)`
  (patch ~3141) guarded by a focus check (patch 3138):
  `if (m_location->TextView()->IsFocus() && m_last_location_text != m_location->Text()) return;`

Requested investigation + fix (either or both):
1. Confirm the engine still calls `on_url_change` for navigations at `2026.51.1`.
   `ViewImplementation.h` changed across ~189 commits; the per-navigation URL
   notification may have been renamed or split (e.g. a `did_finish_loading(url)` /
   `on_navigation` style hook) so the old `on_url_change` only fires on user
   edits. Wire `publish_url()` to whatever hook the engine now calls on load
   commit/finish, matching `UI/Qt`'s Tab at the target tag.
2. The focus-guard early-return suppresses the first update when the location
   field (or the new-tab page's own field) holds focus at load time. Gate the
   skip on "user is actively editing" (modification since focus), not on
   `IsFocus()` alone, so a programmatic load still refreshes the displayed URL.

Knock-on: the Add-Bookmark dialog prefills URL `about:blank` because it reads the
same stale displayed URL; fixing R1 fixes the prefill (evidence
`7/bookmarks/02_add_dialog`).

Suggested shape (illustrative, exact hook name to be confirmed against the tag):

```
-    if (m_location->TextView()->IsFocus() && m_last_location_text != m_location->Text())
-        return;
+    // Only skip when the user is mid-edit, not merely because the field has focus:
+    // a programmatic load must still refresh the shown URL (e.g. new-tab page field focus).
+    if (m_location->TextView()->IsFocus() && m_user_edited_since_focus)
+        return;
```

## R2 (FAIL) — bookmarks bar not shown by default

Observed: no bookmarks bar under the toolbar on first launch with a fresh
profile (evidence `7/bookmarks/01_bar_default`). Baseline `docs/evidence/7/
bookmarks/01_bar_default.png` showed the bar on, populated with the three default
bookmarks. The "Show Bookmarks Bar" item is present in the Bookmarks menu, and
the bar view is built and added to the layout (patch 2773, 2814).

Current visibility derivation (patch 1818–1819):
```
// Upstream 2026.51.1 made show_bookmarks_bar a ShowBookmarksBar enum; ...
message.AddBool("bar_visible", settings().appearance().show_bookmarks_bar != WebView::ShowBookmarksBar::Never);
```

Requested: confirm the default value of the new `ShowBookmarksBar` enum at
`2026.51.1`. If upstream now defaults to `Never` (or the setting is uninitialised
on a fresh profile), the Haiku chrome should either seed the default to the
"visible" value it used before or map `NewTabPageOnly`/`Always` so the bar shows
as in the baseline. Also confirm the bar actually renders (not just `bar_visible`
true) when toggled on via Bookmarks → Show Bookmarks Bar, since gui-a could not
drive the Cmd+Shift+B / menu-item toggle in this run.

## R3 (INCONCLUSIVE) — confirm Cmd+U view-source and the about:newtab load-finish

Two lower-confidence observations for the chrome group to confirm on-box:
- `Cmd+U` (View Source): the capture showed a blank, still-loading "New Tab"
  rather than highlighted source (evidence `7/devtools/viewsource-newtab`). The
  View-menu item exists. Possibly a capture-timing/arg-load race; please confirm
  View Source opens the highlighted-source tab at `2026.51.1`.
- Intermittent stuck load spinner: some fresh launches to a `file://` arg showed a
  blank "New Tab" with the Stop button and spinner persisting, while other launches
  of the same page loaded fully with the Reload button. Suspect a race between the
  initial `about:newtab` tab and the command-line URL load (the "focused tab can be
  a blank new tab" note in the shared brief). Worth confirming the `on_load_finish`/
  `is_loading` hook clears the spinner for `about:newtab`.

## Not a bug
- The yellow active-window title tab is Haiku's native decorator
  (`B_DOCUMENT_WINDOW_LOOK`), unchanged; no action (baseline #6 finding 5).
- New-tab search not navigating on Enter for the word "haiku" is expected: no
  search engine is configured in a fresh profile (baseline README caveat).

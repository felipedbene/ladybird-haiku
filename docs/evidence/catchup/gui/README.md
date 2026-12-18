# GUI evidence re-run at 2026.51.1 (group gui-a) — Refs #48, #42

Re-run of the `main`-branch evidence flows in `docs/evidence/6/` and
`docs/evidence/7/{bookmarks,devtools,downloads,find,history,menubar,omnibox}`
against `bin/ladybird` built from upstream `2026.51.1` with the rebased
`UI/Haiku` chrome (Warm AMI #3 `ami-0a90a1af4c6a18166`, PR #59 / `57d7ec4`).

Box: c9g.8xlarge Graviton, DeBeOS Haiku arm64. The chrome was driven on the
box's remote app_server desktop (`TARGET_SCREEN=10900`, loopback) and captured
with `graviton/scripts/rdcapture.py`. Each launch used a fresh profile
(`Profiles/default` removed before launch). `news.ycombinator.com` (#71) skipped.

## Bottom line
`bin/ladybird` launches, connects to app_server, and renders real pages
(local `file://`, `about:welcome`, the `about:newtab` start page). The window
chrome — native Haiku title decorator, menu bar, tab strip, toolbar — is intact
and the menu bar is fully populated. Two regressions from the LibWebView rebase
block a clean pass: the **location field never reflects the loaded URL** (stuck
at `about:blank`), and the **bookmarks bar is not shown by default**.

## PASS / FAIL

| Flow | Shot(s) | Result | Notes |
|---|---|---|---|
| newtab start page renders | 6/newtab/01-start-page | PASS | Ladybird wordmark, search field, hint, all 6 quick-link tiles render. |
| newtab first-run (before) | 6/newtab/00-first-run-before | PASS | Blank content area on first paint, as in baseline. |
| newtab search navigates | 6/newtab/02-search-navigates | PARTIAL | Cmd+L focuses the omnibox and typed text ("haiku") appears; Enter did not navigate — no search engine is configured in a fresh profile (same caveat as the baseline README). URL-term entry not re-tested. |
| title-bar native decorator (#6 finding 5) | every shot | PASS | The yellow active-window tab is Haiku's own `B_DOCUMENT_WINDOW_LOOK` decorator; Ladybird chrome below uses the panel background. Expected Haiku behaviour, no code change (baseline conclusion holds). |
| tab label: about:welcome | 6/pr8-01-about-welcome-tab | PASS | Tab "Welcome", window "Welcome - Ladybird"; upstream 2026.51.1 welcome page renders (engine picker, colour, toggles). |
| tab label: real `<title>` | 6/pr8-02-real-title-tab | PASS | Tab "Ladybird PR8 Title Test"; page renders; load completes (Reload button). |
| tab label: empty title → URL fallback | 6/pr8-03-empty-title-url-fallback | PASS | Tab and window title fall back to `file:///…/empty.html`. The `on_title_change` hook works. |
| tab label: about:newtab | 6/pr8-04-about-newtab-tab | PASS | Chrome-named "New Tab". |
| menu bar present + populated | 7/menubar/01–08 | PASS | File / Edit / View / History / Bookmarks / Go / Help all open; items and shortcuts match baseline (plus new "New Window in Profile…"). View lists View Source / Developer Tools / JavaScript Console / Downloads. |
| find bar (Cmd+F) | 7/find/02-find-bar-open | PASS | Bar opens with query field, Previous, Next, Match case, Close. Match-count stepping not driven (needs multi-chord typing). |
| history window (Cmd+Y) | 7/history/02-history-window | PASS | Opens `about:history` in a new tab; HistoryUI renders (search field, Clear history). Prior tab keeps its own title. |
| downloads window (Cmd+J) | 7/downloads/01-downloads-window | PASS | Window opens: "No downloads yet.", Open / Show in Tracker / Cancel correctly disabled. In-progress/complete rows not exercised (needs a throttled server). |
| view source (Cmd+U) | 7/devtools/viewsource-newtab | INCONCLUSIVE | Capture shows a blank, still-loading "New Tab" rather than highlighted source. The View-menu item exists; the chord result could not be confirmed in this run. |
| **omnibox URL display** | all shots | **FAIL** | The location field stays `about:blank` after every programmatic load (file://, about:welcome, about:newtab, about:history). It updates when the user types (Cmd+L). The navigation→location-field hook is not wired. |
| **bookmarks bar default** | 7/bookmarks/01_bar_default | **FAIL** | No bookmarks bar under the toolbar on first launch (baseline showed it on, with 3 default bookmarks). "Show Bookmarks Bar" exists in the Bookmarks menu; toggle-on render not confirmed. |
| bookmarks add dialog (Cmd+D) | 7/bookmarks/02_add_dialog | PASS | "Add Bookmark" dialog opens with Name / URL (prefilled from current tab) / Cancel / OK. URL prefill shows `about:blank` — knock-on from the URL-display bug. |

## Not re-run (out of this run's budget / need multi-chord or extra setup)
Omnibox suggestion dropdown & security indicators (need a configured engine and
http/https/file pages), find match-count stepping, bookmarks add/rename/delete +
Cmd+Shift+B toggle + persist-across-relaunch, downloads in-progress/complete/
context-menu, devtools console levels + DevTools loopback dialog. The underlying
commands are all present in the menu bar (evidence `7/menubar`).

See `requests-gui-a.md` for the exact fixes requested of the chrome group (#48).

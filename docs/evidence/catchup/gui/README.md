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

---

# GUI evidence re-run at 2026.51.1 (group gui-b, part B) — Refs #48, #42

Re-run of the `main`-branch evidence flows NOT covered by part A: `docs/evidence/7/{print,profiles,settings,statusbar,tabmgmt,tabstrip}` and `docs/evidence/{10,11,12,13,14,15}`. Same binary and method as part A: `bin/ladybird` from the rebased 2026.51.1 chrome (Warm AMI #3 `ami-0a90a1af4c6a18166`, PR #59 / `57d7ec4`), driven on the box's remote app_server desktop (`TARGET_SCREEN=10900`) and captured with `rdcapture.py` via the `drive.py` harness (`harness/drive.py`).

Fresh profile per launch (`config/settings/Ladybird` removed). Fixtures served from `file:///boot/home/fix/` — a fresh instance's first `http://127.0.0.1:8137/` navigation stalls on RequestServer cold-start on this box, so `file://` (also a secure context) was used for every non-network flow.

## Bottom line
The native chrome widgets all work on 2026.51.1: native `<select>` popup, native color picker, page/link/image context menus and their actions, fullscreen, the WebContent-crash overlay, the per-tab context menu with pin/group/close, favicons + loading throbber + new-tab button, theme-color tab tint, link-hover bubble, native tooltip, and the mailto external-scheme dialog. Two gaps, both traced to what is (not) in this binary rather than to a chrome regression: **geolocation is denied with no prompt** because the PermissionManager permission patch (#53, merged as #74) is not compiled into Warm AMI #3, and **printing/PDF cannot complete** on the stripped builder AMI (no `print_server`; the engine at this pin has no PDF writer). The `about:blank` location-field bug is part A's known FAIL and is not re-reported; note it updates correctly on a tab switch and after a reload.

## PASS / FAIL (part B)

| Flow | Shot(s) | Result | Notes |
|---|---|---|---|
| **#10** native `<select>` dropdown | `10/dropdown-open`, `10/page-after` | PASS | Clicking the control opens a native `BPopUpMenu`: Apple/Banana/Cherry, the "Citrus" optgroup heading greyed, Lemon/Orange indented, disabled Grape greyed. Keyboard pick commits to the DOM — page reads `value=… (change x1)`, so the `change` event fired and the value updated. |
| **#11** `<input type=color>` native picker | `11/02-picker-open…`, `11/03-page-applied` | PASS | Clicking the input opens a native `BColorControl` window seeded Red 255 / Green 0 / Blue 0 (`#ff0000`). Picking a colour and OK commits: page reads `value=#ff00f4 input x3 change x1` — live `input` during the pick and a `change` on OK. |
| **#12** context menus | `12/page-…`, `12/link-…`, `12/image-context-menu`, `12/open-in-new-tab-action` | PASS | Page menu (Back/Forward/Reload/View Source), link menu (Open Link in New Tab/New Window, Copy Link, Download Linked File, Save Link As…), image menu (Open Image in New Tab/Open Image/Copy Image/Copy Image Address/Save Image As…). "Open Link in New Tab" opens a second tab. |
| **#13** Fullscreen API | `13/02-fs-enter`, `13/03-after-esc`, `13/05-after-jsexit` | PASS | `requestFullscreen()` hides all chrome and fills the screen; `Esc` restores the window with chrome; the page's `fullscreenchange` log records `fs=true` then `fs=false`; a second enter + `document.exitFullscreen()` restore again. |
| **#14** geolocation + permission prompt | `14/01-geolocation-result` | **FAIL (binary gap)** | `getCurrentPosition()` on a visible secure (`file://`) page returns **`error code=1 PERMISSION_DENIED` with no prompt**. The native permission prompt (PermissionManager, #53 → merged #74) is **not compiled into Warm AMI #3** (PR #59 chrome). Verifying the new prompt needs a rebuild with `ladybird-haiku-ui-permissions.patch`. See `requests-gui-b.md`. |
| **#15** WebContent crash overlay | `15/02-crash-overlay`, `15/03-reloaded` | PASS | Killing the render process paints "This page has crashed", the page URL, and a **Reload** button. Reload respawns WebContent and reloads the page (location field then shows the real `file://` URL). |
| **#7 print** | `7/print/01-test-page-rendered` | **INCONCLUSIVE (env)** | The 3-page document renders in the chrome. `Cmd+P` produced no native dialog and no log line on this stripped builder AMI (no `print_server`, no Preview, no PDF writer in the engine) — the same builder-environment limit the original `7/print/README.md` documents. Not reproducible here. |
| **#7 profiles** | — | NOT RUN | Skipped for time budget (needs multi-`--profile` launches + a cookie/localStorage isolation harness). |
| **#7 settings** | `7/settings/01-cmd-comma-opens-settings`, `04-cmd-t-opens-new-tab` | PASS (entry point) | `Cmd+,` opens `about:settings`; the WebUI renders fully (Appearance/Search/Startup/Memory/Privacy/Permissions/Content blocking/Advanced). `Cmd+T` opens a new tab. Deeper persistence/search-routing assertions (seeded `Settings.json`) not re-run. Note: **"Show bookmarks bar" defaults to "Never"** in settings — the root of part A's bookmarks-bar FAIL. |
| **#7 statusbar** | `7/statusbar/theme-color`, `link-hover-bubble`, `title-tooltip`, `external-scheme-dialog` | PASS | `theme-color` tints the tab strip purple with readable text; link hover paints the bottom-left target-URL bubble; a `title=` element shows a native `BToolTip`; a `mailto:` link routes to the native "No application is registered to open mailto:" dialog. `clipboard-image` not independently verified. |
| **#7 tabmgmt** | `7/tabmgmt/01…`, `02-tab-context-menu`, `03-pinned-tab`, `04-tab-group-submenu`, `06a-tab-closed`, `06b-reopen-closed-tab` | MOSTLY PASS | Per-tab context menu complete (Reload, Duplicate, Pin Tab, Tab Group ▸, Close Tab / Other / to the Right, Move Tab to New Window). Pin Tab makes a compact tab with no close box. Tab Group ▸ shows **New Group**. Close removes the tab. **Reopen (`Cmd+Shift+T`) reopened a focused tab but as a blank "New Tab" — the closed tab's URL was not restored (PARTIAL).** Drag-reorder not attempted. |
| **#7 tabstrip** | `7/tabstrip/two-tabs`, `alpha-active`, `plus-clicked`, `loading-spinner` | PASS | Three tabs each with a distinct favicon + close glyph; new-tab `+` at the strip end, none on the toolbar. Clicking a tab activates it (accent cue, matching content, URL). `+` appends a focused New Tab and moves. A slow-loading tab shows the spinning throbber in its favicon slot and the toolbar reads **Stop**. `audio-indicator` not exercised (no audio fixture). |
| PDF | `pdf/native-select-dropdown.pdf` | see notes | Inline PDF viewing is not wired in this binary (a hand-built valid `test.pdf` stays blank/loading). Print-to-PDF is unavailable (engine has no PDF writer; builder AMI has no `print_server`). The attached PDF is an evidence artifact (a captured frame), not browser PDF output. |

## Not re-run (time budget / needs extra harness)
`#7 profiles` (cookie/localStorage isolation across `--profile`), `#7 settings` persistence + omnibox search-engine routing (seeded `Settings.json`), `#7 tabmgmt` drag-to-reorder, `#7 tabstrip` audio indicator, `#7 statusbar` rich-clipboard. The underlying chrome entry points are all present.

See `requests-gui-b.md` for the exact requests to the chrome / permissions groups.

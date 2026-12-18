# Requests from gui-b to other groups — Refs #48, #42

Evidence group gui-b owns only `docs/evidence/catchup/gui/`. The items below are
changes in files owned by other groups, stated as requests (brief rule 1).

## 1. Permissions group (#53 / PR #74) — geolocation prompt not in the evidence binary
`docs/evidence/catchup/gui/14/01-geolocation-result.png` shows
`navigator.geolocation.getCurrentPosition()` on a visible secure (`file://`) page
returning `error code=1 PERMISSION_DENIED` **with no prompt** on the Warm-AMI#3
binary (`ami-0a90a1af4c6a18166`, PR #59 chrome). That AMI predates
`ladybird-haiku-ui-permissions.patch` (slot 1, merged to `catchup/2026.51.1` as
`#74`), so the new PermissionManager permission prompt is not compiled in and the
engine falls back to the emulated denial described in the #14 root-cause.

Request: the permissions group (or a rebuild group) should produce GUI evidence of
the geolocation allow/deny prompt on a binary built WITH
`ladybird-haiku-ui-permissions.patch` applied (over `ladybird-haiku-ui.patch` +
`ladybird-622.patch`), i.e. the current `catchup/2026.51.1` chrome rather than the
PR #59 Warm AMI. gui-b did not rebuild the binary (time budget + the feature patch
is owned elsewhere). No chrome-file change is requested of gui-b's scope.

## 2. Chrome group — reopen-closed-tab does not restore the tab URL
`docs/evidence/catchup/gui/7/tabmgmt/06b-reopen-closed-tab.png`: after closing a
`file://` tab and pressing `Cmd+Shift+T`, a tab is reopened and focused, but it
comes up as a blank **"New Tab"** (`about:blank`) instead of reloading the closed
tab's URL. Expected (per `docs/evidence/7/tabmgmt/README.md`): the closed tab is
reopened with its page reloaded. The per-window closed-tab URL stack
(`kMsgCmdReopenClosedTab` in `BrowserWindow`) appears not to capture/restore the
URL for `file://` tabs in the rebased chrome. Please confirm whether this is a
regression from the LibWebView rebase or a `file://`-only edge case.

This is in `UI/Haiku/BrowserWindow.cpp` (chrome-owned); gui-b did not edit it.

## 3. Informational — settings default, not a chrome bug
`docs/evidence/catchup/gui/7/settings/01-cmd-comma-opens-settings.png`: the
`about:settings` Appearance pane shows **"Show bookmarks bar" = "Never"** by
default. This is the source of part A's "bookmarks bar not shown by default" FAIL —
it is the shipped default setting value, not a broken toggle. If the intended
default is to show the bar, the fix is the default in `WebView::Settings`
(engine/LibWebView), not the Haiku chrome.

## Environment limits (not defects, for the record)
- Printing (`#7 print`) and any print-to-PDF cannot complete on the DeBeOS builder
  AMI: no `print_server`, no Print add-ons, no Preview app, and the engine at this
  pin has no PDF writer. Same limit documented in `docs/evidence/7/print/README.md`.
- Inline PDF viewing is not wired in this binary (a valid `test.pdf` stays blank).
- Fresh-instance `http://127.0.0.1` navigation stalls on RequestServer cold-start
  on this box; `file://` was used instead (also a secure context). Not a chrome
  defect, but worth a look if first-load latency is expected to be low.

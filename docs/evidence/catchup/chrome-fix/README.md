# chrome-fix (#48) — GUI evidence re-run fixes on catchup/2026.51.1

Addresses `docs/evidence/catchup/gui/requests-gui-a.md` (R1, R2, R3) and the
geolocation leftover from permissions (#74). All source changes are in
`recipe/patches/ladybird-haiku-ui.patch`, regenerated against upstream
`e73588885f` (2026.51.1) with the base patches applied.

## R1 — location field stuck at about:blank (root cause + fix)

Two independent defects, both fixed:

1. `Tab::publish_url()` read `m_view->url()`. Upstream `url()` returns
   `m_top_level_traversable->active_document_url()` (`Libraries/LibWebView/
   ViewImplementation.cpp`), which still points at the previous document
   (`about:blank` on a fresh tab) during an in-flight navigation. The engine's
   `on_url_change` fires with the *displayed* URL (`m_displayed_url`), and only
   fires again when that value changes — so once it fired with the pending URL,
   reading the lagging `url()` left the bar at `about:blank` with no later
   refresh. Fix: serialize `m_view->displayed_url()`, which is exactly the value
   the callback carries and is what UI/Qt renders
   (`UI/Qt/Tab.cpp`: `m_location_edit->set_url(view().displayed_url())`).

   Confirmed on `e73588885f` that `on_url_change` still fires per navigation:
   `update_displayed_url()` invokes it, and is called from
   `did_change_ongoing_navigation`, `did_change_state` and
   `did_end_uncommitted_navigation`.

2. `BrowserWindow::set_location_text` skipped on `m_location->TextView()->IsFocus()`
   alone. The new-tab page focuses the location field, so the first programmatic
   load was suppressed. Fix: skip only while the user is actively editing
   (`m_location_user_editing`), set from the modification handler and cleared on
   every chrome-driven set. All programmatic writes go through
   `set_location_field_text()`, which raises `m_suppress_location_signal` so a
   programmatic `SetText()` can never be mistaken for a user edit (Haiku's
   `BTextControl::SetText` can emit the modification message on some builds).

Knock-on from the request (Add-Bookmark dialog prefilling `about:blank`) is
fixed by (1): the dialog reads the now-correct displayed URL.

## R2 — bookmarks bar hidden by default (root cause + fix)

Upstream flipped the default to `ShowBookmarksBar::Never`
(`Libraries/LibWebView/Settings.h`: `show_bookmarks_bar { ShowBookmarksBar::Never }`),
so a fresh profile derived `bar_visible = false`. The Haiku chrome treats the
enum as a binary Always/Never toggle. Fix: `BookmarkStore::create` seeds the
appearance setting to `Always` on a fresh profile — the same
`!FileSystem::exists(bookmarks_path)` first-run branch that already seeds the
three default bookmarks (Ladybird, Ladybird GitHub, Ladybird Discord). A later
explicit user toggle persists to the settings file and is honoured.

## R3 — Cmd+U view-source and the about:newtab spinner

Code review on the regenerated tree (on-box confirmation pending — see STATUS):

- View Source is wired: View menu item `kMsgCmdViewSource` (shortcut `U`) →
  `Tab::view_source()`. The gui-a capture showed a still-loading New Tab, which
  matches the capture-timing/arg-load race below rather than a missing action.
- The stuck spinner is the initial `about:newtab` tab racing the command-line
  URL load. `on_loading_state_change` drives `publish_loading_state()`
  (`m_view->is_loading()`); the fresh-profile launch note in the shared brief
  ("the focused tab can be a blank new tab") is the same race. Launching with a
  fresh profile per capture (gui-a `launch.sh … fresh`) avoids the stale-session
  variant.

## #74 — GeolocationProviderHaiku is now position-only

Consent flows through the engine `PermissionManager` (permissions slot patch,
`on_request_permission`), so the provider's own allow/deny BAlert was a
redundant second prompt. Removed: `begin_prompt` + BAlert, `resolve`,
`s_instance`, the BApplication `kMsgGeolocationClosed` handler,
`Dialogs::show_geolocation`, and the `kMsgGeolocationClosed` message code.
`request_current_position` / `start_watching_position` report
`POSITION_UNAVAILABLE` (no sensor) asynchronously on the Core thread.

## Patch-stack verification (git apply --check)

Regenerated `ladybird-haiku-ui.patch` applies, and every downstream slot patch
on the branch still stacks on top of it, in `OPTIONAL_PATCHES` order:

    ladybird-haiku-ui.patch            OK
    ladybird-622.patch                 OK
    ladybird-haiku-ui-permissions.patch OK
    ladybird-haiku-ui-pip.patch        OK

(One placement detail: `set_location_field_text` is declared above
`apply_current_tab_state` in `BrowserWindow.h` so it stays outside the
permissions patch's single hunk window there; the `GeolocationProviderHaiku.h`
include is kept in `Application.cpp` because the pip patch uses it as context.)

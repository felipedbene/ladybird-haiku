# chrome-fix (#48 GUI evidence re-run fixes) — STATUS

Box: i-0e79ff08c18312140 (c9g.8xlarge, ami-0a90a1af4c6a18166), us-east-2.

## Done
- R1 location field: `Tab::publish_url()` now serializes `m_view->displayed_url()` (was `m_view->url()`).
  `url()` returns `active_document_url()`, which lags during an in-flight navigation (about:blank on a fresh
  tab), so the field never refreshed. `displayed_url()` is exactly the URL `on_url_change` hands us and what
  UI/Qt shows. Focus guard in `BrowserWindow::set_location_text` relaxed: skips only while the user is actively
  editing (`m_location_user_editing`), not merely because the field holds focus; programmatic sets go through
  `set_location_field_text()` which guards the modification signal and resets the edit flag.
- R2 bookmarks bar: upstream `ShowBookmarksBar` default flipped to `Never` at 2026.51.1. `BookmarkStore::create`
  now seeds the appearance setting to `Always` on a fresh profile (same first-run branch that seeds the 3
  default bookmarks); an explicit later toggle persists and is honoured.
- #74 geolocation: `GeolocationProviderHaiku` is position-only. Removed the `begin_prompt` BAlert, `resolve`,
  `s_instance`, the BApplication `kMsgGeolocationClosed` handler, `show_geolocation` and the message code.
  Consent now flows through the engine PermissionManager (permissions slot patch); each granted request resolves
  POSITION_UNAVAILABLE (no sensor).

## Verified locally
- Regenerated `recipe/patches/ladybird-haiku-ui.patch` from upstream e73588885f + base patches.
- Full slot stack applies in OPTIONAL_PATCHES order: ui -> 622 -> permissions -> pip (git apply --check).

## Next
- On-box UI rebuild of bin/ladybird; screenshots proving R1/R2; confirm R3 (Cmd+U view-source, about:newtab spinner).

# session (restart) — issue #55 status

Feature: persistent session restore (windows + tabs after normal quit and after a crash)
and memory-pressure tab discarding, on the Haiku UI (UI/Haiku).

Patch: `recipe/patches/ladybird-haiku-ui-session.patch` (slot 3, after permissions,
before pip).

## Done
- Session feature edits recovered from the prior run and turned into the slot-3 patch.
  Touches 6 UI/Haiku files only; no engine (LibWebView) files changed:
  - `Application.cpp/.h`: persistent LibDatabase/SQLite-backed `SessionStore`
    (Session.db under the profile data dir), schema migrate + recover-last-run,
    `restore_session()`, `mark_clean_exit()` on normal quit, `TabDiscarder` construction.
  - `WindowModel.cpp/.h`: `create_restored` / `adopt_restored_tab` (adopt recovered
    session ids, no duplicate rows), `note_tab_url_changed`, hidden-tab discard rearm.
  - `Tab.cpp`: `on_url_change` feeds `note_tab_url_changed`.
  - `main.cpp`: restore before opening the first window on a plain launch; explicit
    URLs (file/command line) bypass restore.
- `git apply --check` of this patch passes on the ui+622 base.

## Next
- Stack-verify: `git apply` permissions → session → pip in order on the base tree.
- Build `bin/ladybird` on the box (`lbcu-session-1` i-06eaef26122220726, c9g.8xlarge)
  with the patch applied.
- Prove on the real desktop (TARGET_SCREEN=10900): 3 windows / several tabs, kill,
  relaunch, all restored — screenshots under this dir.

## Box
- `lbcu-session-1` i-06eaef26122220726 (c9g.8xlarge, us-east-2), base tree
  `/boot/home/lb` at upstream e73588885f + ui + 622 (no permissions/pip applied there).

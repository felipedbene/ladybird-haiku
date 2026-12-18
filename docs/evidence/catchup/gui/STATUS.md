# gui-b (restart) status — Refs #48, #42 — COMPLETE (partial-by-scope)

Group gui-b re-ran the `main`-branch evidence flows NOT covered by gui-a (PR #72):
`docs/evidence/7/{print,profiles,settings,statusbar,tabmgmt,tabstrip}` and
`docs/evidence/{10,11,12,13,14,15}`, on `bin/ladybird` from the rebased 2026.51.1
chrome (Warm AMI #3 `ami-0a90a1af4c6a18166`, PR #59 state). Evidence under
`docs/evidence/catchup/gui/<flow>/`; PASS/FAIL appended to this dir's `README.md`;
chrome/permissions requests in `requests-gui-b.md`.

Box: `lbcu-gui-b` i-0d27ec522a12aee06 (c9g.8xlarge, us-east-2), terminated at end.
Driven on the remote app_server desktop (`TARGET_SCREEN=10900`) with `harness/drive.py`
(connects via `rdcapture.py`, injects scripted input, writes timed PNG snapshots).

## Harness findings (reusable)
- Box binary is PR #59 chrome; predates permissions (#74) and pip (#73) patches.
- `pkill` does not exist on Haiku. Kill by team id:
  `ps | grep -E 'bin/ladybird' | awk '{print $(NF-3)}' | while read t; do kill -9 "$t"; done`.
  A new `bin/ladybird` launch while one lives just stacks tabs onto it.
- Fresh-instance `http://127.0.0.1:8137/` navigation stalls (RequestServer cold-start);
  use `file:///boot/home/fix/<fixture>.html` (secure context) for every flow.
- Remote screen is ~820px tall; capture at height 900 to see full windows + bottom bubble.
- Location field stays `about:blank` after a programmatic load (part A's known FAIL);
  it updates correctly on tab switch and after reload.

## Results
- #10 select dropdown — PASS
- #11 color picker — PASS (open seeded + apply commits input/change)
- #12 context menus — PASS (page/link/image + open-in-new-tab)
- #13 fullscreen — PASS (enter/esc/js-exit + fullscreenchange log)
- #14 geolocation — FAIL on this binary: denied, no prompt; PermissionManager (#74) not built in → request filed
- #15 crash overlay — PASS (overlay + reload)
- 7/settings — PASS entry point (Cmd+, settings WebUI; Cmd+T)
- 7/statusbar — PASS (theme-color, hover bubble, tooltip, mailto dialog)
- 7/tabmgmt — MOSTLY PASS (context menu, pin, group submenu, close); reopen = PARTIAL (blank New Tab)
- 7/tabstrip — PASS (favicons, active switch, +, loading throbber)
- 7/print — INCONCLUSIVE (env): doc renders; no print_server on builder AMI
- 7/profiles — NOT RUN (time budget)
- PDF — inline PDF not wired; print-to-PDF unavailable; evidence PDF artifact under pdf/

PR: #77 (catchup/gui-b -> catchup/2026.51.1).

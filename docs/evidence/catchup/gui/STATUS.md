# gui-b (restart) status — Refs #48, #42

Group gui-b re-runs the `main`-branch evidence flows NOT covered by gui-a (PR #72):
`docs/evidence/7/{print,profiles,settings,statusbar,tabmgmt,tabstrip}` and
`docs/evidence/{10,11,12,13,14,15}`, on `bin/ladybird` built from the rebased
2026.51.1 chrome (Warm AMI #3 `ami-0a90a1af4c6a18166`, PR #59 state). Fresh
screenshots land under `docs/evidence/catchup/gui/<flow>/`.

Box: `lbcu-gui-b` i-0d27ec522a12aee06 (c9g.8xlarge, us-east-2). Driven on the
remote app_server desktop (`TARGET_SCREEN=10900`, loopback) with the on-box
`drive.py` harness (connects via `rdcapture.py`, injects scripted input, writes
timed PNG snapshots within one session).

## Harness findings (apply to anyone driving this box)
- The box binary is PR #59 chrome (rebased UI/Haiku on 2026.51.1); it predates
  the permissions (#74) and pip (#73) patches now on `catchup/2026.51.1`.
- `pkill` does not exist on Haiku. Kill ladybird by team id:
  `ps | grep -E 'bin/ladybird' | awk '{print $(NF-3)}' | while read t; do kill -9 "$t"; done`.
  Launching `bin/ladybird` while one is alive stacks tabs onto it (single-instance forward).
- Fresh-instance `http://127.0.0.1:8137/` navigation is extremely slow / effectively
  stalls (RequestServer cold-start). `file:///boot/home/fix/<fixture>.html` loads
  in a few seconds and is still a secure context — use `file://` for every flow.
- Launch recipe: kill all ladybird teams; `rm -rf /boot/home/config/settings/Ladybird`;
  `TARGET_SCREEN=10900 HOME=/boot/home LD_LIBRARY_PATH=.../lib ./bin/ladybird file://...`.
- Location field stays `about:blank` after any programmatic load (gui-a's known
  URL-display FAIL) — expected here, not re-reported.

## Progress
- [x] #10 select dropdown — PASS (native BPopUpMenu, optgroup + disabled, change fires)
- [x] #13 fullscreen — PASS (enter hides chrome; Esc restores + logs fullscreanchange true/false)
- [ ] #12 context menus
- [ ] #15 crash overlay
- [ ] #11 color picker
- [ ] #14 geolocation / permission prompt
- [ ] 7/statusbar, 7/tabstrip, 7/tabmgmt, 7/profiles, 7/settings, 7/print, PDF

Next: #12, #15, statusbar, tabstrip via `file://`.

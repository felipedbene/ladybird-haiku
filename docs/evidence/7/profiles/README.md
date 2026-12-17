# Evidence — private windows and profiles (#7)

Captured on native Haiku (DeBeOS) hardware, Graviton `c9g.8xlarge`, build `build-599`
(`UI/Haiku` chrome, `bin/Ladybird`). The browser rendered to the box's remote
`app_server` desktop (`TARGET_SCREEN=10900`); frames were read with the project's
`rdcapture.py`. The test page `probe.html` was served from `http://127.0.0.1:8137/`
(loopback only). It reads `document.cookie` and `localStorage`, and when loaded with
`?set=<V>` writes `probe=<V>` to both.

## Private windows

| # | File | Shows |
|---|------|-------|
| 1 | `01-normal-cookie-localstorage-set.png` | Normal window at `probe.html?set=NORMAL`: `COOKIE: probe=NORMAL`, `LOCALSTORAGE: NORMAL`. |
| 2 | `02-private-window-marker.png` | New private window opened with Cmd+Shift+N (`kMsgCmdNewPrivateWindow`). Visual markers: title `... (Private)` and the purple **Private** badge at the head of the toolbar. Opens a single `about:newtab` (no Welcome). |
| 3 | `03-private-isolated-none.png` | Same private window navigated to `probe.html` (same origin as #1). `COOKIE: (none)`, `LOCALSTORAGE: (none)` — the private session does not see the normal session's cookie/storage. |
| 4 | `04-private-set-value.png` | `probe.html?set=PRIVATE` in the private window: `COOKIE: probe=PRIVATE`, `LOCALSTORAGE: PRIVATE`. |
| 5 | `05-private-reopened-none.png` | Private window closed, a fresh private window opened and navigated to `probe.html`: `COOKIE: (none)`, `LOCALSTORAGE: (none)` — the private data did not persist. |

### On-disk corroboration (default profile store)

After the run, the default session's on-disk stores were inspected at
`~/config/non-packaged/data/Ladybird/Profiles/default/`:

- `Ladybird.db` (cookies + storage) contains `probe=NORMAL`; the string `PRIVATE` is
  absent from `Ladybird.db`, `History.db` and `Sessions.db` (and their WALs).
- `History.db` contains only `http://127.0.0.1:8137/probe.html?set=NORMAL` — the private
  window's visits (`probe.html`, `probe.html?set=PRIVATE`) were not recorded. History is
  unchanged by private browsing.

## Profiles

| # | File | Shows |
|---|------|-------|
| 6 | `06-profile-alpha-cookie.png` | `Ladybird --profile alpha probe.html?set=ALPHA`: `COOKIE: probe=ALPHA`, `LOCALSTORAGE: ALPHA`. A separate process with its own config/data directory. |
| 7 | `07-profile-beta-isolated.png` | `Ladybird --profile beta probe.html` (same origin): `COOKIE: (none)`, `LOCALSTORAGE: (none)` — profile `beta` does not see profile `alpha`'s data. |
| 8 | `08-profile-prompt.png` | The in-app **Open Profile** prompt (Cmd+Shift+M). Typing a name and pressing Open launches a separate Ladybird bound to that profile (`Application::launch_profile_window`). |

### On-disk corroboration (profiles)

- Three separate profile trees exist under both config
  (`~/config/settings/Ladybird/Profiles/{default,alpha,beta,work}`) and data
  (`~/config/non-packaged/data/Ladybird/Profiles/...`), each with its own
  `Settings.json`, `Bookmarks.json` and `Ladybird.db`.
- `alpha/Ladybird.db` contains `probe=ALPHA`; `beta/Ladybird.db` contains no `probe`
  cookie — the profiles are isolated on disk.
- Driving the in-app prompt with the name `work` created a new
  `Profiles/work/` tree, confirming the prompt launches a `--profile work` process.

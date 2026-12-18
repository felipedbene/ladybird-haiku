# Evidence: permission prompts and site settings (issue #53)

Built from upstream tag `2026.51.1` (`e73588885f`) with the Haiku patch stack plus
`ladybird-haiku-ui-permissions.patch`, on a native Graviton Haiku arm64 box
(`bin/ladybird` relinked clean). Driven on the box's remote `app_server` desktop
(`TARGET_SCREEN=10900`, 1200x760) and captured with the project `rdcapture.py`.

Test page served over loopback `http://127.0.0.1:8000/` (a secure context, so the
Geolocation and Notification APIs are allowed); it calls
`navigator.geolocation.getCurrentPosition()` on load. The browser ran with a
self-contained profile (`--profile-path`), so permissions persist to
`<profile>/config/Permissions.json`.

## Screenshots

1. `01-prompt.png` — first visit: the permission prompt
   "127.0.0.1:8000 wants to know your location" with Never allow / Allow this time /
   Allow while visiting. Proves the engine's request reaches
   `WebViewBridge::on_request_permission` and the Haiku BAlert renders.
2. `02-granted.png` — after clicking "Allow while visiting": no second prompt; the
   page reports `geolocation: error 2 Position unavailable` (Haiku has no location
   sensor, so the position provider resolves PositionUnavailable — the consent is
   what persisted).
3. `03-restart-persisted.png` — browser killed and relaunched on the same profile:
   the page loads with no re-prompt, because the grant was read back from disk.
4. `04-site-settings.png` — the security-button panel on the granted site: a
   Camera / Location / Microphone / Notifications submenu each (Ask / Allow / Block)
   plus "Reset permissions for this site".
5. `05-site-settings-nonsite.png` — the same panel on `about:blank` (an opaque
   origin): "Permissions: not available for this page".
6. `06-revoke-restart.png` — after "Reset permissions for this site" and a restart:
   the prompt reappears, because the site returned to asking and the revoke persisted.

## Persistence transcript (`<profile>/config/Permissions.json`)

Grant, then restart (unchanged):

```
BEFORE restart: {"version":1,"decisions":[{"origin":"http://127.0.0.1:8000","permission":"geolocation","decision":"allow"}],"embargoes":[]}
AFTER  restart: {"version":1,"decisions":[{"origin":"http://127.0.0.1:8000","permission":"geolocation","decision":"allow"}],"embargoes":[]}
```

Revoke via the panel's Reset, then restart (unchanged):

```
BEFORE reset:   {"version":1,"decisions":[{"origin":"http://127.0.0.1:8000","permission":"geolocation","decision":"allow"}],"embargoes":[]}
AFTER  reset:   {"version":1,"decisions":[],"embargoes":[]}
AFTER  restart: {"version":1,"decisions":[],"embargoes":[]}
```

Granting and revoking a permission both persist across restarts (issue #53 "Done when").

## Build

`ninja -C build-core bin/ladybird` — exit 0, `bin/ladybird` relinked. The binary
tested here is built from exactly the tree `ladybird-haiku-ui-permissions.patch`
produces (the patch is the diff between the pre-patch tree and the verified tree).

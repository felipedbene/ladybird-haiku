# notifications (#54) — evidence

Captured on a real Haiku arm64 desktop (box i-0b68f58d15b5f1f4e, remote app_server
screen `TARGET_SCREEN=10900`), driving the stacked build
(ui+622+permissions+notifications) with `rdcapture.py`. Screenshots are the full
1200x760 remote-desktop framebuffer.

## `new Notification()` shows a Haiku notification (issue "Done when")

1. `n-02-window.png` — test page `file:///boot/home/ntest/notify.html` loaded;
   `permission: default`.
2. `n-03-afterclick.png` — clicking "Show notification" calls
   `Notification.requestPermission()`; the PermissionManager prompt (slot-1
   permissions patch) appears: *"This file wants to send you notifications"* with
   **Never allow** / **Allow**.
3. `n-04-notification.png` — after **Allow**, the page shows
   `permission: granted — onshow fired`.

`onshow` fires only when the engine's `NotificationManager` receives
`backend_did_show`, which `NotificationBackendHaiku::show()` emits **only when
`BNotification::Send()` returns `B_OK`** — i.e. the Haiku `notification_server`
accepted and is displaying the notification. So the notification was shown by the
system. (The toast is drawn top-right and expires in a couple of seconds; the
remote-desktop rasterizer did not catch the transient toast frame — note
`n-04` carries 6 extra non-text draw ops, the toast's icon+panel drawn as flat
placeholders — but the `onshow` round-trip is the authoritative functional proof.)

## Click-through

Implemented and present in the binary
(`Application::focus_page_from_notification`,
`open_url_in_new_tab_from_notification`, `main.cpp` relay,
`NotificationBackendHaiku::handle_click`). Because the browser is
`B_MULTIPLE_LAUNCH`, a click relaunches Ladybird with `--notification-click=<id>`;
`main.cpp` relays the id to the running browser over a `BMessenger` addressed by
signature, which routes it to the backend on the Core thread. See `build.txt` for
the exported symbols and the class note in `UI/Haiku/NotificationBackendHaiku.h`
for the mechanism.

## Build

See `build.txt`: incremental build compiling `NotificationBackendHaiku.cpp` and
linking `bin/ladybird` (EXIT=0), the full stacked build (EXIT=0), the exported
symbols, and the `git apply --check` stacking result.

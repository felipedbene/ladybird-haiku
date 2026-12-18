# notifications (issue #54) — status: DONE (pending human review)

Slot 2 feature patch `recipe/patches/ladybird-haiku-ui-notifications.patch`
(applies after permissions, before session/pip). PR #78 -> catchup/2026.51.1.

## Done + proven
- Haiku `NotificationBackend` on `BNotification` (`UI/Haiku/NotificationBackendHaiku.{h,cpp}`),
  wired as `Application::create_notification_backend()`.
- Click-through: `--notification-click=<id>` OnClickArg -> main.cpp BMessenger relay ->
  `LadybirdBApplication::MessageReceived` -> backend `handle_click` on the Core thread ->
  `NotificationManager` focuses the tab (`focus_page_from_notification`) or reopens the
  origin (`open_url_in_new_tab_from_notification`).
- Builds (EXIT=0) incrementally and in the full ui+622+permissions+notifications stack.
- Stacks clean: git apply --check permissions -> notifications -> pip.
- Real-desktop proof: permission prompt -> grant -> `new Notification()` -> `onshow fired`
  (notification_server accepted/displayed it). Screenshots in this folder.

## Box
- i-0b68f58d15b5f1f4e (c9g.8xlarge, us-east-2) — TERMINATED at end of run.

## Artifacts
- Binary: s3://haiku-graviton-668984504585-us-east-2/staging/ladybird-catchup/notifications/ladybird-notifications-perm-stack (sha256 ab0e690c6564e55b53bc677733d8c74e9d255588904b1dd5774627c821c94b70)
- Screenshots: s3://.../ladybird-catchup/notifications/shots/

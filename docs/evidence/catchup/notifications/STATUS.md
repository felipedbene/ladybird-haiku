# notifications (issue #54) — status

Slot 2 feature patch: `recipe/patches/ladybird-haiku-ui-notifications.patch`
(applies after permissions, before session/pip).

## Done
- Haiku `NotificationBackend` on `BNotification` (`UI/Haiku/NotificationBackendHaiku.{h,cpp}`),
  wired as `Application::create_notification_backend()`.
- Click-through: notification carries `--notification-click=<id>` as an OnClickArg; a click
  relaunches Ladybird (B_MULTIPLE_LAUNCH), `main.cpp` relays the id to the running browser over
  a BMessenger addressed by signature, `LadybirdBApplication` routes it to the backend on the
  Core thread, and `NotificationManager` focuses the originating tab
  (`Application::focus_page_from_notification`) or reopens the origin
  (`Application::open_url_in_new_tab_from_notification`).

## Next
- Build on box, prove `new Notification()` on a real Haiku desktop (screenshots), inject a
  click and capture tab focus.

## Box
- i-0b68f58d15b5f1f4e (c9g.8xlarge, us-east-2), warm AMI #3 tree at /boot/home/lb.

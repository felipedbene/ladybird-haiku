# Picture-in-Picture (issue #56) — evidence

Feature group **features**. Patch: `recipe/patches/ladybird-haiku-ui-pip.patch` (slot 4,
applied after `ladybird-haiku-ui.patch` and `ladybird-622.patch`).

## What was built

Upstream 2026.51.1 carries full Picture-in-Picture support in the engine:
`Libraries/LibWebView/PictureInPictureManager.{h,cpp}` runs in the chrome process and,
when a page puts a `<video>` into Picture-in-Picture, calls the virtual
`WebView::Application::create_picture_in_picture_window(WebContentPage&, CanonicalTraversable&, Gfx::IntSize)`.
The Haiku front end is the direct (non-Hub) model, so the only UI work is:

1. `UI/Haiku/Application`: `supports_picture_in_picture()` returns `true`, and
   `create_picture_in_picture_window(...)` builds a Haiku window for the engine's PiP page.
2. `UI/Haiku/PictureInPictureWindow.{h,cpp}` (new): a floating, always-on-top
   `BWindow` (`B_FLOATING_ALL_WINDOW_FEEL`, title "Picture-in-Picture") that hosts the
   PiP page through the existing `WebViewBridge` + `PageView` + `PresentSurface` path — the
   same surface/frame flow every tab uses, so the popped-out video paints and plays on its
   own looper thread. The engine's Back-to-tab / Close overlay controls are enabled on the
   view and their activations are forwarded; a user close of the window reports
   `on_close(VideoKeepsPlaying::No)` to the manager.

The manager owns the returned window and drives open / hide / resize / close / back-to-tab;
the UI object talks to its `BWindow` only through a `BMessenger`, and window-thread events
(user close, resize) are posted back to the Core thread and resolved through a view-id
registry — no cross-thread LibWebView access.

## How it was proven (real Haiku desktop)

- Box: Warm AMI #3 `ami-0a90a1af4c6a18166`, `c9g.24xlarge`, us-east-2. Tree at tag
  `2026.51.1` (`e73588885f`), built in `/boot/home/lb/build-core`.
- `ninja ladybird` relinked `bin/ladybird` with `PictureInPictureWindow.cpp` compiled in
  (1803/1803 steps, clean link).
- Driven over the app_server RemoteHWInterface (loopback `TARGET_SCREEN=10900`), captured
  with `rdcapture.py`. `bin/ladybird` launched with `--temporary-profile` on a local test
  page (`piptest.html`) that loads `Tests/LibMedia/big_buck_bunny_5s.webm` and toggles PiP
  on a page click.

## Screenshots

1. `pip_baseline.png` — the test page loaded; the `<video>` element present (black, not yet
   playing).
2. `pip_popped.png` — after triggering PiP: a floating **"Picture-in-Picture"** window in the
   bottom-right corner plays the Big Buck Bunny frame; the originating page shows the engine's
   "Playing in picture-in-picture" / "Bring video back" placeholder.
3. `pip_returned.png` — after leaving PiP: the floating window is gone and the video is back
   in the page, still playing.

This satisfies issue #56 "Done when: a video pops out, keeps playing, and returns to the page."

## Reproduce

```sh
export HOME=/boot/home TARGET_SCREEN=10900
cd /boot/home/lb/build-core
./bin/ladybird --temporary-profile file:///boot/home/piptest.html &
# click the page to enter PiP; click again (empty area) to return
python3 rdcapture.py --host 127.0.0.1 --port 10900 \
  --cookie-file /boot/system/settings/remote_desktop/session_cookie.10900 \
  --workload click --workload-point 150,650 --png shot.png --seconds 9
```

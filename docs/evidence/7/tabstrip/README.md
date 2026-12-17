# Tab strip track — favicons, audio and loading indicators, active-tab cue, new-tab button

Issues #6 (findings 3 and 4) and #7 (favicons, tab audio indicator, loading progress in the tab).

## What changed

All changes are confined to the native Haiku chrome (`UI/Haiku/`) and are carried in
`ladybird-haiku-ui.patch`. Seven files are touched:

| File | Change |
|---|---|
| `UI/Haiku/Messages.h` | Four Core↔window message codes in the track's `'Z'` namespace: `kMsgTabFavicon`, `kMsgTabAudio`, `kMsgToggleTabMute`, and the TabStrip-internal `kMsgTabStripThrob`. |
| `UI/Haiku/Tab.h` / `Tab.cpp` | Wire `on_favicon_change` and `on_audio_play_state_changed`; `publish_favicon` (normalizes the `Gfx::Bitmap` to BGRA32 and ships the pixels as plain data), `publish_audio_state`, and `toggle_mute` (`toggle_page_mute_state`). |
| `UI/Haiku/TabStrip.h` / `TabStrip.cpp` | Per-tab favicon (`BBitmap`), loading and audio state; favicon slot that shows a spinning throbber while loading (driven by a `BMessageRunner` that runs only while a tab loads); a speaker glyph when a tab is audible or muted; a stronger active-tab cue (document background + a control-highlight accent bar on the top edge); and a new-tab `+` button at the end of the strip. `MouseDown` gains only the `+` hit test and the speaker mute-toggle hit test. |
| `UI/Haiku/BrowserWindow.h` / `BrowserWindow.cpp` | New-tab `BButton` removed from the toolbar (now lives in the strip); handlers for `kMsgTabFavicon` (rebuilds a `BBitmap` and hands it to the strip), `kMsgTabAudio`, `kMsgToggleTabMute`; `kMsgTabLoading` also forwards the loading flag to the strip. |

## Hook signatures (verified against the engine headers at 90998c5d)

- `Function<void(Optional<Gfx::Bitmap const&>)> on_favicon_change;` — single argument; an empty optional clears the tab icon.
- `Function<void(Web::HTML::AudioPlayState)> on_audio_play_state_changed;` (`ViewImplementation.h:490`); `audio_play_state()` at `:349`.
- `Web::HTML::MuteState page_mute_state() const` / `void toggle_page_mute_state()` — `ViewImplementation.h:649-650`.
- `AudioPlayState { Paused, Playing }`, `MuteState { Muted, Unmuted }` — `LibWebCommon/HTML/AudioPlayState.h`.

Thread discipline is preserved: favicon pixels and audio flags cross from the Core thread to the window
thread only as plain data in a `BMessage`; no `BView` is touched on the Core thread, and the `BBitmap` is
built on the window thread in `BrowserWindow::MessageReceived`.

The tab-strip indicators are drawn from rects, lines, bitmaps and text only, so they render identically in
replayed remote-desktop captures (which do not paint polygons, arcs or ellipses).

## Build

`ninja ladybird WebContent WebDriver headless-shot` is green on the DeBeOS/Haiku arm64 builder; `bin/Ladybird`
links and runs. The regenerated `ladybird-haiku-ui.patch` applies cleanly on a fresh `C0`
(90998c5d + `ladybird-haiku.patch`), `ladybird-haiku-622.patch` applies unchanged after it, and the patch
differs from the `p1-base` patch only in the seven files above.

## Behavioral proof (native chrome on the box's remote app_server screen)

| Capture | Shows |
|---|---|
| `two-tabs.png` | Three tabs each with a real favicon (Ladybird on Welcome, red on Alpha, blue on Bravo), a close glyph, and the new-tab `+` at the end of the strip; the toolbar below has no `+`. |
| `alpha-active.png` | After clicking the Alpha tab: it becomes the active tab (accent cue + document background), the window title, location field (`a.html`) and page content ("Alpha page") all match it. |
| `plus-clicked.png` | Clicking `+` appends a "New Tab" after the last tab and focuses the location field; the `+` moves to the new end. |
| `loading-spinner.png` | A tab loading `127.0.0.1:8099/slow` shows the spinning throbber in its favicon slot; the toolbar button reads **Stop**. |
| `audio-indicator.png` | A tab playing `audio.html` shows the speaker glyph between the label and the close glyph. |

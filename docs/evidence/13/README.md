# Issue #13 — Fullscreen API evidence

Captured on a native Graviton Haiku builder (package revision 6 recipe, Ladybird
upstream 90998c5d) by driving the built `bin/Ladybird` with WebDriver and
capturing the app_server remote desktop (`TARGET_SCREEN=10900`) with
`rdcapture.py`. Test page: `docs/evidence/13/` source is the in-repo
fullscreen-test page (a button calling `element.requestFullscreen()`, logging
every `fullscreenchange` into the DOM).

| File | State |
|------|-------|
| `01-before.png` | Page loaded, windowed. Title bar, tab strip and toolbar visible; stage reads `NOT FULLSCREEN`. |
| `02-fs-enter.png` | After the Enter-fullscreen click. The window covers the whole 1280×800 screen, all chrome is hidden, stage reads `FULLSCREEN`. |
| `03-after-esc.png` | After pressing `Esc`. Window restored to its prior frame with chrome back; DOM log records `fullscreenchange -> fullscreenElement=null`. |
| `04-fs-again.png` | Second entry into fullscreen (chrome hidden again). |
| `05-after-jsexit.png` | After `document.exitFullscreen()`. Window restored again; DOM log records the JS-initiated exit. |
| `domlog.txt` | The page's `fullscreenchange` log for the whole sequence. |

Native-chrome trace from the same run (window frame before/after):

```
Ladybird(Haiku): entered fullscreen, window now 1279x799
Ladybird(Haiku): exited fullscreen, window restored to 1023x760   # Esc
Ladybird(Haiku): entered fullscreen, window now 1279x799
Ladybird(Haiku): exited fullscreen, window restored to 1023x760   # document.exitFullscreen()
```

Both exit paths (Esc and JS) restore the exact pre-fullscreen frame. Escape is
handled by the engine (LibWeb `EventHandler` runs "fully exit fullscreen"), which
routes through the same `on_exit_fullscreen_window` hook as `exitFullscreen()`.

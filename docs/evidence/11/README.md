# Evidence — issue #11: `<input type=color>` wired to a native Haiku picker

Built on a c9g.8xlarge Graviton builder from the fix/11-p0 branch (Ladybird
rev-6 recipe). Ladybird was driven over WebDriver on the box's remote app_server
desktop (TARGET_SCREEN=10900); frames captured with the project rdcapture.py
client. The native color chooser was exercised through the BColorControl's own
message path (scripted with `hey`): a value change posts the control's change
message (live `input`), OK posts the commit message (`change`).

| Step | File | Shows |
|------|------|-------|
| 1 | 01-page-initial-ff0000.png | Test page loaded; `<input type=color>` value `#ff0000` |
| 2 | 02-picker-open-initial-color.png | Clicking the input opens a native BColorControl window seeded with Red 255 / Green 0 / Blue 0 |
| 3 | 03-page-applied-0000ff.png | After picking blue and OK: page value `#0000ff`, `input x2, change x1`, swatch blue |

`colortest.html` is the test page (a color input mirroring its value and event
counts into the page on `input`/`change`).

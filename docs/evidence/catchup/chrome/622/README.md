# #622 damage tracking — status on the 2026.51.1 chrome (release gate for #49)

Validated live on the real Haiku remote desktop of box `i-0b824c6c152d39bbd` (DeBeOS arm64, Warm AMI #2).
app_server's RemoteHWInterface (`TARGET_SCREEN=10900`) comes up at boot; `rdcapture.py` connects with the per-boot
cookie and is the measuring instrument (it decodes the RP draw-op stream and reports per-op byte counts).

## Done
1. **`bin/ladybird` builds and runs the native Interface Kit chrome on the real desktop.** Captures show
   danluu.com rendered in the native window (title bar, menu bar, tab strip, toolbar) — `scroll_off.png`,
   `scroll_on.png`.
2. **`DamageRefinement.h` re-attached to the new paint path** (`ladybird-622.patch`): `present_front_bitmap`
   runs `find_vertical_shift` + `residual_rects` + `copy_changed` over the full frame; `PageView` replays the
   scroll band as a `CopyBits` and invalidates only the residual rects, drawing the clip region rect by rect.
   Compiles clean (RC=0). Toggle: `LADYBIRD_HAIKU_DAMAGE_REFINE=0` falls back to the plain damage-rect copy.
3. **test-622 PASSES** on the box (`ALL PASS`; mutation arms fail 18/2/83 of 400) — the pure logic, incl. the
   residual-vs-band model, is correct.
4. **A scroll-ghosting bug was found and fixed live.** First A/B capture (same 31-notch scroll on danluu.com,
   1200×760):

   | Mode | Wire bytes | RP_DRAW_BITMAP | Display |
   |---|---|---|---|
   | refinement OFF (`=0`) | 23,084,526 | 76 ops / 22.75 MB | **clean** (`scroll_off.png`) |
   | refinement ON, pre-fix | 21,915,420 | 62 ops / 21.64 MB | **ghosted** rows (`scroll_on.png`) |

   Root cause: `copy_changed` overwrote `m_surface->bitmap` with the new frame *before* `residual_rects` ran, so
   `residual_rects` compared new-against-new, reported zero residuals, and the changed rows a blit does not fix
   were left stale on screen. **Fix (pushed):** compute `residual_rects` on the old pixels first, then
   `copy_changed`. test-622's `residual-ignores-band` mutation arm covers exactly this path.

## Not completed (ran out of session time; needs a corrected harness)
**A clean post-fix quantitative A/B on a loaded danluu scroll was not captured.** After the fix, repeated
`bin/ladybird` relaunches accumulated tabs (session restore), so the focused tab in the later captures was a
loading `about:blank` new tab (`fix_settle.png`, `clean_scroll.png`), and those byte numbers (≈0.6 MB) measured a
blank page, not a scroll. The only captures with real danluu content are the pre-fix A/B above.

To finish the #49 gate, on a box with the desktop up:
1. Launch exactly one `bin/ladybird https://danluu.com/` into a fresh profile (no session restore), confirm the
   danluu tab is loaded and focused with a settle capture (no workload) — assert no ghosting post-fix.
2. `rdcapture --workload scroll --json` with refinement ON vs OFF; bytes/notch = scroll bytes / 31.
3. Install `ladybird` revision 7 from the live repo in a separate prefix and run the same workload; assert
   ON ≤ rev7 (the gate). rev7 shipped the original refinement, so the OFF path alone would regress against it —
   the refinement (now fixed) is what keeps parity.

## Per-op detail (first A/B, full census in the staged JSON)
Staged: `s3://haiku-graviton-668984504585-us-east-2/staging/ladybird-catchup/chrome/evidence/`
(`scroll_on.png`, `scroll_off.png`, `scroll_on.json`, `scroll_off.json`, `desk.png`). RP_DRAW_BITMAP dominates
(~98.7% of bytes); the refinement's job is to replace those full-viewport bitmaps on scroll with one
RP_COPY_RECT plus small residual fills.

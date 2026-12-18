# #622 damage tracking — status on the 2026.51.1 chrome (release gate for #49)

## Bottom line
- `DamageRefinement.h` (pure, host-independent) carries forward unchanged and its unit reproducer **passes** on the
  real Haiku arm64 box (test-622, below).
- The new `UI/Haiku` paint path already does **basic damage-rect partial-copy** (`WebViewBridge::present_front_bitmap`
  copies only `m_pending_damage`, not the whole viewport), so the gross #622 regression — full-viewport damage on
  every keystroke/scroll — is **already avoided**.
- The **finer refinement** (per-row `memcmp` shrink + vertical-scroll blit replay) is **not yet wired** into the new
  present path, and **cannot be validated on this builder**: it only manifests during live scrolling on an
  app_server display, and its benefit is bytes-on-the-wire over the remote desktop. See "What is missing".

## test-622 (DamageRefinement.h correctness) — PASS
Built and run on `i-0b824c6c152d39bbd` (DeBeOS Haiku arm64, c9g.24xlarge) against the `DamageRefinement.h` applied
by `recipe/patches/ladybird-622.patch`:

```
clang++ -std=c++20 -O1 -g -Wall -Wextra -I<hdr> -o t test-622/test_damage.cpp
./t mutate
mutation no-stale-replay: 18/400 wrong; no-pending-damage-seed: 2/400 wrong; residual-ignores-band: 83/400 wrong
ALL PASS
```
The oracle is "the screen equals the last frame" over 400 random scroll/edit/expose sequences; the three mutation
arms each leave wrong pixels (the test catches regressions). Note: `test-622/run.sh` still extracts the header from
`../ladybird-622.patch`; since the patch moved to `recipe/patches/`, the header was taken from the applied tree
instead (run.sh path fix is a follow-up).

## Re-attach design (ready to implement + validate on a display box)
The hook point is `WebViewBridge::present_front_bitmap()` (Core thread), which now has both frames in hand:
- old / on-screen = `m_surface->bitmap` (the displayed `BBitmap`, full size);
- new = `backing_stores().displayed_frame()->shared_image_buffer->bitmap_if_present()` (full engine frame).

Both are BGRA 4-byte. On a non-first frame (`!m_present_needs_full_copy`), over the full `width x height`:
1. `auto shift = DamageRefinement::find_vertical_shift(dest, dest_pitch, src, src_pitch, width, height, scratch, 32);`
   (`scratch` = `2*height` `uint64_t`, a reused member buffer; `32` = `minimum_scroll_rows`).
2. `DamageRefinement::copy_changed(dest, dest_pitch, src, src_pitch, {0,0,width,height}, shift.top, shift.bottom);`
   — copies changed pixels into `m_surface->bitmap` (band rows copied but not reported; the window blits them).
3. `DamageRefinement::residual_rects(dest, dest_pitch, src, src_pitch, width, height, shift.dy, shift.top,
   shift.bottom, out, PresentSurface::max_damage_rects, &area)` — the small rects still wrong after the blit.
4. Store into `PresentSurface` (new fields): `damage_rects[]` + `damage_rect_count`, and `scroll_pending`,
   `scroll_dy`, `scroll_top`, `scroll_bottom`.

`PageView` (window thread) then, on `kMsgFrameReady`: if `scroll_pending`, `CopyBits` the band shifted by `dy`,
re-invalidate the rows painted from the new frame before the blit (`painted_while_scroll_pending`), then
`Invalidate` each `damage_rects[i]` (instead of the bounding box). `PageView::Draw` draws the clip region rect by
rect so two far-apart damage rects do not cost one bounding-box bitmap on the wire. This is the exact structure the
original `ladybird-622.patch` used against the pre-rebase present path; it is a faithful port to the new
`present_front_bitmap` / `displayed_frame()` model.

## What is missing (cannot be produced on this builder)
1. **A display / app_server.** The box is a headless EC2 builder: `app_server` is installed but not running (no
   framebuffer), so the native chrome cannot open a window. The scroll-blit path only executes when a real window
   scrolls, so the re-attach's interactive correctness (no visual artifacts) cannot be observed here.
2. **A remote-desktop session.** The #49 gate is "bytes per keystroke / per scroll notch no worse than revision 7"
   measured over the DeBeOS remote desktop. That needs a live RDP/VNC session to the Haiku desktop and a byte
   counter on the wire — not available from a headless SSM-driven builder.

Both require running the native chrome on a **DeBeOS desktop (VNC/remote-desktop) box**, not this build host. The
re-attach above should be implemented and then validated there before the #49 release gate closes.

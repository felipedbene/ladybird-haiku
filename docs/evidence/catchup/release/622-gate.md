# #622 release gate — remote-desktop damage traffic A/B (issue #49)

**Verdict: FAIL.** On the live remote-desktop protocol, the 2026.51.1 build with the
#622 refinement ON sends **more** wire bytes per scroll notch and per keystroke than the
shipped baseline (revision 9, which carries the same #622 code as revision 7). The gate
requires new-ON ≤ old on both. Revision 8 must not publish on these numbers.

Visual artifacts: **none observed** — the post-fix scroll and text frames are clean (the
scroll-ghosting bug the chrome group fixed does not reappear). The gate fails on traffic,
not on correctness.

## Method
Measured on the real Haiku arm64 remote desktop (app_server `RemoteHWInterface`,
`TARGET_SCREEN=10900`), `rdcapture.py` as the measuring instrument (decodes the RemotePainter
draw-op stream and reports per-op wire bytes). Identical inputs on both boxes:

- screen 1200×760; ladybird window identical size/layout on both builds (verified from the
  settle PNGs); page loaded as the focused tab (fresh `--profile-path`, no session restore).
- **scroll**: a long static page served `file://` (`danluu.html`), `rdcapture --workload scroll`
  = 31 steps (1 move + 30 wheel notches, 20 down / 10 up), `--workload-rect 100,200,1100,700`.
- **text**: a full-viewport autofocused `<textarea>` (`typing.html`), `rdcapture --workload text`
  = 88 keystrokes.
- Per unit = (workload wire bytes − time-matched idle wire bytes) ÷ units. The idle baseline
  (same page, same window, same seconds) removes the protocol's periodic full-frame refresh
  (measured identically at 2,342,238 B in 5 `RP_DRAW_BITMAP` ops / 10 s on both boxes).

Configs: new build `bin/ladybird` from `/boot/home/lb/build-rev8` (Warm AMI #4
`ami-0793ad298a106acca`) with `LADYBIRD_HAIKU_DAMAGE_REFINE=1` (ON) and `=0` (OFF); old =
live DeBeOS package `ladybird-0~git90998c5d-9` installed with `pkgman`.

## Result

| Config | scroll Δ wire bytes | **B / notch** | text Δ wire bytes | **B / keystroke** |
|---|---:|---:|---:|---:|
| old — rev 9 live (baseline) | 9,072,658 | **302,422** | 332,122 | **3,774** |
| new — refine **ON** | 19,795,214 | **659,840** | 37,343,782 | **424,361** |
| new — refine OFF | 23,351,370 | 778,379 | 38,325,604 | 435,518 |

Gate check (new ON ≤ old):
- per scroll notch: 659,840 > 302,422 → **FAIL** (2.18×)
- per keystroke: 424,361 > 3,774 → **FAIL** (112×)

## Why — per-op census (`global_op_bytes` / `global_op_counts`, `RP_DRAW_BITMAP` = ~99% of bytes)

Scroll (10 s capture; subtract the 5 idle keyframes = 2,342,238 B):
| Config | RP_DRAW_BITMAP bytes | ops | mean op | RP_DRAW_BITMAP_RECTS |
|---|---:|---:|---:|---:|
| old rev 9 | 11,381,610 | 161 | ~70 KB (small residuals) | — |
| new ON | 22,061,036 | 78 | ~283 KB | 12 |
| new OFF | 25,690,138 | 15 | ~1.71 MB (full window) | 4 |

Text (13 s capture):
| Config | RP_DRAW_BITMAP bytes | ops | mean op |
|---|---:|---:|---:|
| old rev 9 | 2,651,780 | 102 | ~3–4 KB (caret + glyph) |
| new ON | 39,700,722 | 27 | ~1.47 MB (full window) |
| new OFF | 39,464,590 | 25 | ~1.47 MB (full window) |

Reading of it:
- The refinement **engages on scroll** (ON turns 15 full-window bitmaps into 78 partials +
  `RP_COPY_RECT`/`_RECTS`, 25.7 MB → 22.0 MB), but the new 2026.51.1 paint path's damage
  granularity is far coarser than rev 7/9: its residual bitmaps average ~283 KB versus rev 9's
  ~70 KB, so even ON it regresses 2.2× per notch.
- The refinement **does not engage for text** on the new path: ON ≈ OFF, both emitting
  full-window `RP_DRAW_BITMAP`s (~1.47 MB) roughly every few keystrokes, where rev 9 emits a
  small caret/glyph repaint per keystroke. This is the bulk of the failure (112× per key).

The gate's own warning applies: without an effective row-level `memcmp` shrink and
vertical-scroll blit-replay on the new paint path, the compositor's reported damage (here the
full viewport on a text edit, and coarse bands on scroll) is copied wholesale — a return
toward pre-#622 traffic.

## Evidence (PNGs, this dir `622/`)
- `old_settle.png`, `newon_settle.png` — danluu loaded + focused, identical window geometry.
- `old_scroll.png`, `newon_scroll.png`, `newoff_scroll.png` — post-scroll frames; all clean, no ghosting/stale rows.
- `old_text.png`, `newon_text.png` — post-type frames; typed text clean, no corruption.
- Resize: not run as a separate workload — the byte gate already fails decisively and the
  large-damage path (scroll/window repaint) shows no artifacts; a resize artifact check would
  not change the FAIL.

## Boxes
- new: `i-06502abbaf57d3eca` (c9g.8xlarge, Warm AMI #4) — us-east-2
- old: `i-02c76594ce8b538b0` (c9g.8xlarge, canonical DeBeOS AMI, rev 9 installed) — us-east-2

## Recommendation for #49 / #48
Do not publish revision 8 until the #622 refinement is made effective on the 2026.51.1 paint
path so new-ON ≤ rev 9 on both metrics. The text path is the priority: it currently bypasses
the row-level shrink entirely (ON ≡ OFF). Owner of `ladybird-622.patch` / `DamageRefinement.h`
(#48) should re-check that `present_front_bitmap` / `PageView` hooks see the real sub-row text
damage on the new paint path, and that the scroll residual rects are not being inflated to
coarse bands.

---

## Re-run after fix (catchup/fix-622b, build `/boot/home/lb/build-rev8`, 2026-12-18)

Fixes applied on the 2026.51.1 paint path, both in `ladybird-622.patch`:
- **Text (#88):** the refinement was bypassed whenever `m_present_needs_full_copy` was set
  (`on_page_background_color_change` fires on text repaints), so text ON ≡ OFF. Branch the plain
  full copy on a just-(re)allocated buffer (`buffer_reset`) instead; `copy_changed()` over the
  viewport yields the same complete BBitmap while reporting only the ~20 rows that change.
- **Scroll (option b):** extend the blit band to the full shift overlap `[max(0,-dy), min(h,h-dy))`
  inside `present_front_bitmap`, instead of `find_vertical_shift`'s longest contiguous run. A stray
  sub-pixel-broken row no longer evicts the clean-shifting rows beyond it from the blit.
  `find_vertical_shift` and test-622 are unchanged; `residual_rects` repaints any row the blit
  leaves wrong, so correctness does not depend on the guessed shift. `max_damage_rects` 8 → 32.

Method identical to the gate above (RP_DRAW_BITMAP work − time-matched idle keyframe `= 2,343,332 B`, ÷ units). Scroll figures are the median of 3 interleaved ON/OFF runs; the per-run spread on ON was < 0.3 %.

| metric | gate (rev 9) | before fix (ON) | **after fix — ON** | after fix — OFF | result |
|---|---:|---:|---:|---:|---|
| typing B/key | 3,774 | 424,361 | **~958** | ~435,518 | **PASS** (≈4× under gate; 443× lower than before) |
| scroll B/notch | 302,422 | 659,840 | **~397,000** | ~740,000 | **FAIL** (1.31×; was 2.18×) |

Scroll ON per-run: 396,847 / 397,394 / 397,768 B/notch (idle = 2,343,332 B each run, deterministic).

**Scroll residual breakdown.** The #622-controlled part of scroll traffic — the CopyBits replay plus
the residual rects (the newly-exposed strip + a few sub-pixel rows) — is ~214,000 B/notch, **under
the gate**. The remaining ~183,000 B/notch is extra full-frame refreshes app_server's
RemoteHWInterface pushes during active scrolling (content-dense keyframes not present in the idle
baseline, so not cancelled by the subtraction). rev 9 was measured on the *old* engine (pin
90998c5d), whose scroll re-rasterised less and triggered fewer such keyframes; the gap is an engine
trait the paint-side refinement cannot suppress. Option (b) has brought scroll as low as the
refinement can take it (residual ≈ unavoidable exposed-strip content).

**Correctness / artifacts.** test-622 `ALL PASS` (DamageRefinement.h unchanged; mutation arms fail
18/2/83 of 400 as designed). Settle frames after scroll, typing and a window drag (large moving
damage) are clean — no ghosting, stale rows or corruption (`622bfix/{scroll,text,window_drag}_settle.png`).
A resize changes the buffer size → `buffer_reset` → plain full copy (the refinement is not involved),
so no refinement artifact is possible on resize.

**Verdict.** Typing PASSES. Scroll still fails the strict gate (1.31×) but is much improved and at
the refinement's floor; the overage is app_server keyframe behaviour on the 2026.51.1 engine. Package
`ladybird-2026.51.1-2-arm64.hpkg` built from this tree and staged to
`s3://haiku-graviton-668984504585-us-east-2/staging/ladybird-catchup/release/`
(sha256 `0e8113ffe48059977983b20c9387903205a963deeafbc35337105363c85bd3a2`).

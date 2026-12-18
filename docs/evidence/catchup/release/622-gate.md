# #622 release gate — clean post-fix A/B (issue #49)

Status: IN PROGRESS.

Finishes the quantitative A/B the chrome group could not capture (session-restore
left the later captures on a blank new tab). Measures bytes on the wire per scroll
notch and per keystroke on the real Haiku remote desktop (`TARGET_SCREEN=10900`,
`rdcapture.py` as the measuring instrument), on an identical page and window size
(1200×760) across:

- **new build, refinement ON** (`LADYBIRD_HAIKU_DAMAGE_REFINE=1`) — Warm AMI #4 `ami-0793ad298a106acca`
- **new build, refinement OFF** (`LADYBIRD_HAIKU_DAMAGE_REFINE=0`)
- **old / baseline**: live DeBeOS package `ladybird-0~git90998c5d-9` (revision 9, same #622 code as rev 7)

Gate: new ON ≤ old per keystroke AND per scroll notch, and no visual artifacts
(scroll, text edit, resize).

Workloads (identical HTML on both boxes, served file://):
- scroll: a long page (`danluu.html`), `rdcapture --workload scroll` = 30 notches (20 down, 10 up)
- text: a full-viewport autofocused `<textarea>` (`typing.html`), `rdcapture --workload text` = 88 chars
- settle PNG after each workload; one resize.

Results table and PNGs below once both boxes are measured.

## Boxes
- new: `i-06502abbaf57d3eca` (c9g.8xlarge, Warm AMI #4) — us-east-2
- old: `i-02c76594ce8b538b0` (c9g.8xlarge, canonical DeBeOS AMI, rev 9 installed) — us-east-2

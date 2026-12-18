# fix-622 STATUS (final)

- Box: lbcu-release-1 i-0c3e6edc0d6618f93 (c9g.24xlarge, us-east-2, RUNNING, LEFT RUNNING). Build tree /boot/home/lb/build-rev8.
- Done: root-caused the text 112× failure (m_present_needs_full_copy bypassed the refinement on text presents); fix 1 lands in ladybird-622.patch; text now ~1,159 B/key (gate <= 3,774) PASS, no artifacts. Patch regenerated + verified (git apply --check OK, reproduces build byte-for-byte, stack-safe). test-622 ALL PASS.
- Scroll: diagnosed (find_vertical_shift returns only the longest contiguous run; a stray sub-pixel row fragments the band). Extent-band candidate cuts residual 8.6× and passes the random pixel oracle but fails 3 contract fixtures, so NOT shipped. Shipped scroll ON = 614,939 B/notch (gate 302,422) FAIL. Recommendation recorded in 622-fix.md for #48.
- Not done (ran to time budget): package rebuild (package/build-package.sh) + S3 stage. The fix is one isolated hunk in ladybird-622.patch; a packaging run reproduces rev8 with it.
- Gate verdict: FAIL overall (scroll); the dominant text failure is fixed.

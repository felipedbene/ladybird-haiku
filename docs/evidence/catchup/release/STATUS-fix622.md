# fix-622 STATUS

- Box: lbcu-release-1 i-0c3e6edc0d6618f93 (c9g.24xlarge, us-east-2, RUNNING). Build tree /boot/home/lb/build-rev8.
- Done: clone + branch catchup/fix-622 from origin/catchup/2026.51.1; harness (run622.sh, rdcapture.py, danluu.html, typing.html) on box; EICE tunnel :2222 up.
- Next: instrument present_front_bitmap to confirm which branch text frames take (full-copy vs refine), diagnose text bypass, fix, measure.
- Hypothesis: text frames take the m_present_needs_full_copy branch (ON≡OFF), bypassing the refinement.

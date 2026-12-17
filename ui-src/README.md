# UI/Haiku working sources (catch-up only)

Plain-file copy of `UI/Haiku/` taken from `ladybird-haiku-ui.patch` (pin `90998c5d`) plus the
three stores re-homed from `UI/Qt` at tag `2026.51.1` (`BookmarkStore`, `SessionStore`,
`SessionHistorySnapshotStorage`). The chrome sub-groups edit these files in parallel; the
chrome integrator regenerates `ladybird-haiku-ui.patch` from this tree against `e73588885f`
and removes this directory before the branch merges.

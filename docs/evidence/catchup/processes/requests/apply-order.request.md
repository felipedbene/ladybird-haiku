<!-- Copyright (c) 2026 Amazon.com and Affiliates. -->
<!-- SPDX-License-Identifier: CC-BY-4.0 -->

# Request to `core`: wire `ladybird-services-haiku.patch` into the apply sequence (#45)

The patch stack is applied by `phase_lbpatch()` in
`recipe/scripts/run-wall-build.sh` (core-owned), and documented in
`recipe/README.md` §"The stack is two patches, applied in order". The new file
`recipe/patches/ladybird-services-haiku.patch` (owned by #45) is inert until it
is added to that sequence.

Request: when #44 rebases the apply sequence for pin `e73588885f`, apply the
services patch with `git apply`, immediately AFTER `ladybird-haiku.patch` and
before the UI/Haiku patch:

```sh
patch -p1 --no-backup-if-mismatch < "$RECIPE/patches/ladybird-haiku.patch"
git apply "$RECIPE/patches/ladybird-services-haiku.patch"   # <-- add (#45)
git apply "$UI_PATCH"
...
```

Notes:
- The services patch is a single-file, clean unified diff
  (`Services/RendererSandbox.h`). `git apply` is appropriate (it is strict about
  context and all-or-nothing); `patch -p1` also applies it cleanly.
- It touches a file that neither `ladybird-haiku.patch` nor the UI/Haiku patch
  touches, so it is order-independent among them; applying it right after the
  port patch is the safe convention.
- Also add it to the `recipe/README.md` manual apply list next to the
  `git apply <repo>/recipe/patches/ladybird-haiku.patch` line.

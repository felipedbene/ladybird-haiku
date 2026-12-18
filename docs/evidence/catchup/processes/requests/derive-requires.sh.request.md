<!-- Copyright (c) 2026 Amazon.com and Affiliates. -->
<!-- SPDX-License-Identifier: CC-BY-4.0 -->

# Request to `core`/`release`: `package/derive-requires.sh` (#45)

`package/derive-requires.sh` is owned by `core`. It derives the package's
`requires{}` mechanically from the DT_NEEDED entries of every ELF in the package
root; it hardcodes no binary names. The binary renames in #45 therefore need no
edit here.

Two coordination points for the new binaries:

1. **No change needed for the headless package.** The headless subset
   (`ladybird-render`, `ladybird-gpu`, `ladybird-net`, `ladybird-image`,
   `ladybird-driver`) links the same engine libraries the current package already
   ships; `derive-requires.sh` will resolve them unchanged.

2. **New services may add new DT_NEEDED or dlopen'd libraries.** When the native
   chrome (#48) and media services (#46) are packaged, their binaries
   (`ladybird-audio`, `ladybird-video`, `ladybird-media`, `ladybird-webrtc`,
   `ladybird-camera`, `ladybird-hub`) may introduce sonames not currently in
   `POLICY`/`RUNTIME_EXTRA`. `derive-requires.sh` fails closed on an
   `UNRESOLVED` soname, so this surfaces at package time rather than silently.
   - DT_NEEDED libraries pulled in by the media stack (ffmpeg majors, etc.) are
     #46's dependency-build responsibility; add any `POLICY` floor lines there.
   - Anything loaded with `dlopen()` is invisible to DT_NEEDED and must be added
     to `RUNTIME_EXTRA` with a reason (the audio/camera backends owned by #46 are
     the likely source).

No concrete edit is requested from #45 at this time; this records the mechanism
so the owning groups add the right lines when their binaries enter the package.

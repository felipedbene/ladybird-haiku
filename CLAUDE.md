# CLAUDE.md — ladybird-haiku

Native [Ladybird](https://github.com/LadybirdBrowser/ladybird) browser port for
**DeBeOS on AWS Graviton (arm64 Haiku)**. Read `README.md` first — it is the
self-contained overview (status, install, what each file is, the audio backend
design). The wave write-ups (`README-wave1.md`, `-wave2.md`, `-wave3.md`) record
how the port cleared each milestone. `recipe/README.md` is the full builder
reproduction recipe (scripts, wrappers, patches, pkg-config shims, versions).

## Layout

- Top level — the port itself: the current tree patch
  (`ladybird-haiku-arm64-wave3.patch`, superseding the wave 1/2 patches), the
  audio backend patch, the UI patch, build scripts, and the rendering evidence
  PNGs.
- `angle-shim/` — GLES/EGL headers authored from the Khronos specs plus the
  no-device GL backend. The platform has no GPU/GL device; WebGL is present but
  reports no device.
- `headless-shot/` — the minimal non-Qt chrome that navigates to a URL and
  screenshots it.
- `package/` — hpkg build scripts for Ladybird and its new dependencies
  (`icu78`, `ffmpeg7`, `libpng16` with APNG, `simdjson`, `libtommath`).
- `test-622/` — the damage-tracking regression reproducer.
- `recipe/` — the from-scratch builder reproduction (`patches/`, `pkgconfig/`,
  `scripts/`, `skia/`, `wrappers/`).

## Hard constraints (do not regress these)

- **CPU raster only.** Rendering is Skia CPU raster. The platform has no GPU or
  GL device; do not assume EGL/GLES is real — the `angle-shim` backend reports
  no device by design.
- **Patches track upstream by wave.** The wave 3 patch is the live one. Keep the
  superseded wave 1/2 patches for history; do not fold or delete them.
- **Audio is callback-only.** The `BSoundPlayer` backend does all work in the
  buffer callback — no extra thread, no semaphore, no blocking call in the audio
  path. See the "Audio" section of `README.md` for why each choice is forced by
  the Haiku media kit; do not reintroduce blocking calls (`Stop`, `SetVolume`,
  `Latency`) on the callback path.

## Ecosystem

Part of [DeBeOS](https://github.com/felipedbene/Haiku-Graviton). The OS, drivers
and bake pipeline live in that repo; this repository is the browser port only.

## Keeping current with upstream

Upstream ships a tagged alpha ~weekly. A daily GitHub Actions job
(`.github/workflows/upstream-apply-check.yml`, logic in
`.github/scripts/upstream-apply-check.sh`) dry-runs the patch stack against the
newest upstream release tag and files one `catch-up` issue when a patch stops
applying. The pin-bump policy, how to read the report, the proposed per-area
split of `recipe/patches/ladybird-haiku.patch`, and the list of Haiku changes to
send upstream all live in [`docs/upstream-tracking.md`](docs/upstream-tracking.md).
Note: the `schedule` trigger only fires once the workflow is on the default
branch; before then, run it on demand from the Actions tab.

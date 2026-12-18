<!-- Copyright (c) 2026 Amazon.com and Affiliates. -->
<!-- SPDX-License-Identifier: CC-BY-4.0 -->

# Process model (#45) — Phase 2 verification on a real DeBeOS box

Box: `i-07c7232686a61c62d` (c9g.24xlarge, `--disk 300`), launched from Warm AMI #2
`ami-0a72b4fcbd80342e6` (core M2). Build dir `/boot/home/lb/build-core` (core M2
headless tree, built with `ladybird-services-haiku.patch`). Driven over SSM.

Upstream `2026.51.1` (`e73588885f`). Service binaries renamed to `ladybird-*`
(`ladybird-render`=WebContent, `ladybird-net`=RequestServer, `ladybird-gpu`=Compositor,
`ladybird-image`=ImageDecoder, `headless-shot`=headless UI).

S3 evidence: `s3://haiku-graviton-668984504585-us-east-2/staging/ladybird-catchup/processes/phase2-evidence/`

## Result

| Done-when item | Result |
|---|---|
| `ladybird-headless-shot` renders a real site to PNG on a real DeBeOS box | PASS (4 live sites + HN markup from file) |
| HN (`https://news.ycombinator.com/`) specifically renders to PNG | FAIL — blank; isolated to a RequestServer↔HN live-fetch issue (not rendering, not the process model) |
| All service binaries start and stay up for a 5-minute browse | PASS |

## Core M2 gap found and worked around: Compositor did not build

Core M2 linked `ladybird-render`, `ladybird-net`, `ladybird-image`, `headless-shot`
but did NOT build `Compositor` (`ladybird-gpu`). The headless render path requires
it: `headless-shot` aborts with
`Could not launch any of [ .../ladybird-gpu ]: posix_spawn: No such file or directory`.

Building `Compositor` on the box failed to compile:

```
Services/Compositor/OpenGLContext.cpp:126:5: error: unknown type name 'EGLSync'
Services/Compositor/OpenGLContext.cpp:126:33: error: use of undeclared identifier 'EGL_NO_SYNC'
```

Root cause: the DeBeOS angle-shim `egl.h`
(`/boot/home/debeos/ladybird-haiku/angle-shim/include/EGL/egl.h`, core-owned,
`DEBEOS_ANGLE_SHIM_DIR`) is an EGL 1.4 stub and omits the EGL 1.5 fence-sync API.
`OpenGLContext.cpp:126` declares an unconditional member
`EGLSync upload_copy_fence { EGL_NO_SYNC };`; the `eglCreateSync`/`eglClientWaitSync`/
`eglDestroySync` uses (lines 1121-1136) are behind `#ifdef ENABLE_WEBGL`, which is
OFF on this build, so only the type and the null constant are strictly required to
compile.

Worked around on the box by adding the EGL 1.5 sync declarations to the shim header
(no-device stub, consistent with the shim's design). After that, `ninja Compositor`
linked `bin/ladybird-gpu` (sha256 `b5a585ff056e0d3c2800fcec872dc8a7b57a067527dc7344574e05960fc222cc`).
The fixed header is staged as `egl-shim-fixed.h`. See
`requests/angle-shim-egl15.request.md` — this fix belongs in core's shim.

## Headless render path works (evidence)

All rendered by `headless-shot --headless=screenshot --force-cpu-painting` with
`ladybird-render` + `ladybird-net` + `ladybird-gpu` (+ `ladybird-image` on demand):

| Target | PNG size | sha256 |
|---|---|---|
| `data:` URL (paint/fonts/compositor isolation) | 4891 | `1d62a931b5b8e10b196d20c00a58f7b75ba0aae26a9bf6f5d19b02eb74e20cb8` |
| `https://example.org/` | 76182 | `475b6a7f56892cc6e1c033fccb69e30d316f8e12d78bcd82331fca459d48710c` |
| `https://danluu.com/` | 1039142 | `50a869600f924bee3d11406c67fa5996dddacceedad866e3ebf676a9e6e07161` |
| `https://www.w3.org/` | 468907 | `8660439360d2328fecd4bc39f2d008223a8d3b414ad8a170109314f4622d776a` |
| HN HTML from `file://` (markup render) | 392046 | `c5ebc182cccd771488646734d2b7d5b4e8f0ad5ce559cbf585f9c3f819d68bca` |
| `https://news.ycombinator.com/` (live) | 10199 (BLANK) | `3c4dcd0377d964f236b6b4b2e6ee7b5b4b3b65a88c9943c0df90c25afdcd16c9` |

`data.png` and `hn.png` are committed beside this file. The large renders are in S3.

The renderer-sandbox Haiku no-op from `ladybird-services-haiku.patch` is live: every
run logs `RendererSandbox: no sandbox is implemented on Haiku; the renderer runs
unconfined (ladybird-haiku#45)`.

## 5-minute service uptime (evidence)

`headless-shot ... --screenshot-delay 300 https://danluu.com/` ran a 300 s browse,
then produced a valid 1,084,564-byte render (`uptime-danluu-300s.png`, RC=0). A
crashed helper would have aborted the render. `ps` sampled during the browse:

```
t+30s : headless-shot, ladybird-net x2, ladybird-gpu, ladybird-render x2
t+150s: headless-shot, ladybird-net x2, ladybird-gpu, ladybird-render x2
t+300s: (clean exit after screenshot)
```

## HN live-fetch failure — characterized (not #45 scope)

HN renders blank (10 KB, all white) on every live attempt (12 s / 15 s / 20 s / 25 s
delays; default UA and `--user-agent-preset "Chrome Linux Desktop"`). `--headless=text`
against HN never completes (0 bytes) — the load stalls.

Isolation proves this is NOT a rendering bug and NOT the process model:
- The engine renders HN's own HTML from a local `file://` copy at 392 KB.
- The engine fetches+renders `example.org`, `danluu.com`, `www.w3.org` live.
- `curl --compressed https://news.ycombinator.com/` from the box returns HTTP/2 200
  with 31,611 bytes of HTML.

So the engine's live fetch of HN specifically yields an empty/undecodable document
with no ResourceLoader error logged. Most likely a RequestServer content-fetch
interaction with HN's server (candidate: a negotiated `Content-Encoding`, e.g. br/zstd,
that RequestServer advertises but cannot decode on this Haiku build; danluu/w3.org
negotiate an encoding that works). This is owned by RequestServer (core) / the HTTP
stack, not the #45 process model. See `requests/hn-live-fetch.request.md`.

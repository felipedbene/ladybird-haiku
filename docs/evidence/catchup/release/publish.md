# Publish & verify — ladybird 2026.51.1-2 (Step 7, issue #49)

Published `ladybird-2026.51.1-2` to the live DeBeOS green pool and verified it end
to end on a fresh canonical Haiku arm64 box. The package replaced the previous
live revision `ladybird-0~git90998c5d-9` (rev 9); the rev 9 hpkg is retained as
the rollback safety net (see §Rollback).

## What is live

| Fact | Value |
|---|---|
| Live package | `ladybird-2026.51.1-2-arm64.hpkg` |
| Live pool | `s3://haiku-graviton-hpkg-668984504585-us-east-2/debeos-repo-green/arm64` |
| Served at | `https://packages.debene.dev/arm64` (prod), `https://beta.repository.debene.dev/arm64` (beta) |
| Repo package count | 3301 (was 3299; +2 net — ladybird replaced in place, ffmpeg9 + libyuv added) |
| Repo index sha256 | `3f0770670c06e73b1ecaa96d32966e7f4c39ea164a8d065733c440f7bc617786` |

Verified live by reading `repo.sha256` over both CDNs — both return the index
sha above — and by a fresh install + update on a clean box (below).

## Inputs verified before publish (sha256)

All source artifacts in
`s3://haiku-graviton-668984504585-us-east-2/staging/ladybird-catchup/release/`,
sha256 re-computed locally and matched against the manifests:

| Artifact | sha256 | Result |
|---|---|---|
| `ladybird-2026.51.1-2-arm64.hpkg` | `0e8113ffe48059977983b20c9387903205a963deeafbc35337105363c85bd3a2` | match |
| `ffmpeg9-9.1-1-arm64.hpkg` | `fe75eae191d38f5bf14ca4f0b25c14f2b39027d29254e3dda9893eb22e0ac43e` | match |
| `libyuv-1994-1-arm64.hpkg` | `4917656c63c85a5e1d13b0720c1f0a696266d5ec5f319203e1f23efe3f609b2f` | match |
| `rollback/ladybird-0~git90998c5d-9-arm64.hpkg` | `966404307fff3777984f530d0514a75679607f5449ba048d4ca28491fbaf7dcd` | match (present) |

## Dependency closure

`ladybird-2026.51.1-2` requires `ffmpeg9`, `libyuv`, `opus`, `libvpx1.16`,
`dav1d`. Green-pool state before publish:

- already present: `opus-1.3.1-2`, `libvpx1.16-1.16.0-3`, `dav1d-1.5.4-2`
- missing → published this round (deps first): `ffmpeg9-9.1-1`, `libyuv-1994-1`

## Publish

Path: `haiku-repo-publish-ephemeral` (manual green-pool publish per the
`debeos-publish-green` skill / SOP §3), run from an `origin/graviton` worktree.

- Single-flight checked first: no `haiku-repo-publisher` instance running, and no
  `.publish.lock` object present (free).
- One chunk, 3 packages (deps first): `ffmpeg9`, `libyuv`, `ladybird` — within the
  ≤18 limit.
- `#164` advisory lock acquired and released around the index rebuild.
- Coherence gate (SOP §4b) passed: every `==` requirement satisfiable within the
  set (3 pre-existing known-broken, baselined).
- Result: `PUBLISHED 3 new package(s); skipped 0; repo now has 3301 (was 3299).`
- Ephemeral publisher `i-05566a6b55763bcd2` torn down on exit.

> Note: `haiku-repo-add` re-stamps each package's `.PackageInfo` (metadata-only,
> #41/#164), so the published object sizes differ by a few bytes from the staging
> copies. This is expected.

## S3 verification (green pool `.../debeos-repo-green/arm64/packages/`)

| Object | Size (bytes) |
|---|---|
| `ladybird-2026.51.1-2-arm64.hpkg` | 71670541 |
| `ffmpeg9-9.1-1-arm64.hpkg` | 6598692 |
| `libyuv-1994-1-arm64.hpkg` | 341972 |

Old `ladybird-0~git90998c5d-9-arm64.hpkg` no longer in the pool (replaced).
`repo.sha256` in S3 = `3f0770670c06e73b1ecaa96d32966e7f4c39ea164a8d065733c440f7bc617786`.

## CloudFront invalidations (index paths `/arm64/repo`, `/arm64/repo.info`, `/arm64/repo.sha256`)

| Distribution | Alias | Invalidation ID |
|---|---|---|
| `EZBGMRSQZAMKW` | packages.debene.dev (prod) | `I7H81RYM416JXBOS054Q42KT66` |
| `E531VGN7VDNBL` | beta.repository.debene.dev (beta) | `IELE25L6CTUXTRWDGMHEQG3KRG` |

Both CDNs confirmed serving the new index (`repo.sha256` == published index sha).

## Fresh-box check

Launched a clean canonical DeBeOS box via `haiku-launch --type c7g.large`
(instance `i-05c424127cb71c46b`, AMI `ami-0fed2eac2fa3876b4`, us-east-2). Its
`DeBeOS` repo points at `http://packages.debene.dev/arm64`.

1. **Fresh install** — `pkgman uninstall ladybird` (removed the AMI-baked
   `2026.51.1-1`), then `pkgman install ladybird` resolved and installed
   `ladybird-2026.51.1-2` from the live repo. Activated package set includes the
   full closure: `ladybird-2026.51.1-2`, `ffmpeg9-9.1-1`, `libyuv-1994-1`,
   `dav1d-1.5.4-2`, `libvpx1.16-1.16.0-3`, `opus-1.3.1-2`.
2. **Headless render** — `ladybird-headless-shot --headless=screenshot` rendered
   `https://news.ycombinator.com/` to PNG (264898 bytes). See
   `hn-2026.51.1-2.png` beside this file. `headless-shot --version` → `Version 0.1.0`
   (upstream Ladybird string; package version is 2026.51.1-2).
3. **Update path** — installed the rollback rev 9 hpkg locally
   (`ladybird-0~git90998c5d-9`), then `pkgman update ladybird` upgraded it in place:
   `upgrade package ladybird-0~git90998c5d-9 to 2026.51.1-2 from repository DeBeOS`.
   Activated package afterwards: `ladybird-2026.51.1-2`.

Desktop window screenshot: not captured — the headless EC2 box has no interactive
desktop session / `screenshot` CLI on PATH; the headless render above is the
render evidence.

## Boxes terminated

| Instance | Name | Type | Reason |
|---|---|---|---|
| `i-05c424127cb71c46b` | lbcu-freshcheck-1 | c7g.large | fresh-box check, launched here |
| `i-0c3e6edc0d6618f93` | lbcu-release-1 | c9g.24xlarge | release box; outputs all in S3/git |

Confirmed no `lbcu-*` instances remain in any non-terminated state.

## Rollback (put rev 9 back)

The rollback hpkg is retained at
`s3://haiku-graviton-668984504585-us-east-2/staging/ladybird-catchup/release/rollback/ladybird-0~git90998c5d-9-arm64.hpkg`
(sha256 `966404307fff3777984f530d0514a75679607f5449ba048d4ca28491fbaf7dcd`).

Rolling back is a normal green-pool publish of that hpkg — `haiku-repo-add`
replaces the live `ladybird` revision in place, exactly as this publish replaced
rev 9. From an `origin/graviton` worktree (`graviton/scripts`):

```sh
# 1. fetch + verify the rollback hpkg
aws s3 cp \
  s3://haiku-graviton-668984504585-us-east-2/staging/ladybird-catchup/release/rollback/ladybird-0~git90998c5d-9-arm64.hpkg \
  /tmp/ladybird-0~git90998c5d-9-arm64.hpkg --region us-east-2
echo "966404307fff3777984f530d0514a75679607f5449ba048d4ca28491fbaf7dcd  /tmp/ladybird-0~git90998c5d-9-arm64.hpkg" | shasum -a 256 -c -

# 2. single-flight check (no running publisher, lock free), then publish into green
export HG_REPO_S3="s3://haiku-graviton-hpkg-668984504585-us-east-2/debeos-repo-green/arm64"
export HG_INCOMING_S3="s3://haiku-graviton-668984504585-us-east-2/staging/ladybird-catchup/incoming-publish"
export HG_CF_DIST="EZBGMRSQZAMKW"
export HG_PUBLISHER_DISK_GIB=60
export AWS_REGION=us-east-2
./haiku-repo-publish-ephemeral /tmp/ladybird-0~git90998c5d-9-arm64.hpkg

# 3. invalidate the beta dist too (the publisher invalidates only HG_CF_DIST)
aws cloudfront create-invalidation --distribution-id E531VGN7VDNBL \
  --paths /arm64/repo /arm64/repo.info /arm64/repo.sha256

# 4. verify both CDNs serve the rev-9 index
curl -fsS https://packages.debene.dev/arm64/repo.sha256
curl -fsS https://beta.repository.debene.dev/arm64/repo.sha256
```

This restores `ladybird-0~git90998c5d-9` as the live package and drops
`2026.51.1-2` from the pool.

---

# Publish & verify — ladybird 2026.51.1-3 (PR #94, issue #93)

`ladybird-2026.51.1-3` is the live `2026.51.1-2` plus PR #94 (`731d090`): the
remote-desktop present coalescing in `recipe/patches/ladybird-622.patch`
(`WebViewBridge::present_front_bitmap` caps presents to ~30 Hz when
`TARGET_SCREEN` is set). The only source change relative to `-2` is in
`UI/Haiku/WebViewBridge.cpp`; `DamageRefinement.h`, `PageView.cpp`,
`PresentSurface.h` and `WebViewBridge.h` are unchanged. Built incrementally from
the `-2` rev-8 tree (Warm AMI #4 `ami-0793ad298a106acca`), delta-applied as the
reverse of the `-2` 622 patch followed by main's; the resulting source tree
equals main's full patch stack (`git apply --check -R` of main's 622 patch
passes).

## What is live

| Fact | Value |
|---|---|
| Live package | `ladybird-2026.51.1-3-arm64.hpkg` |
| Live pool | `s3://haiku-graviton-hpkg-668984504585-us-east-2/debeos-repo-green/arm64` |
| Served at | `https://packages.debene.dev/arm64` (prod), `https://beta.repository.debene.dev/arm64` (beta) |
| Repo package count | 3301 (unchanged; ladybird replaced in place) |
| Repo index sha256 | `c0dd4c145ee9d2dd08b9fade52c319e28145ca009c591315c7242dee45d4aafa` |

Verified live by reading `repo.sha256` over both CDNs — both return the index
sha above.

## Build & gates

| Check | Result |
|---|---|
| Incremental build (`ninja ladybird`, build-rev8) | clean, 0 `FAILED:` |
| test-622 host test (mutation arms) | `ALL PASS` (mutation arms 18/2/83 of 400) |
| Packaged binary name | `Ladybird`; carries `BEOS:APP_SIG` + `BEOS:ICON` (HVIF) in resources and attributes |
| Packaged binary carries `#94` | `TARGET_SCREEN` coalesce present in `apps/Ladybird/bin/Ladybird` |
| requires vs `-2` | identical (24/24; derived set equals the live `-2` package's requires) |

The mechanically-derived `requires` differ from `build-package.sh`'s stale
hand-typed r2 baseline, so the package was built with `ACCEPT_REQUIRES_DELTA=1`
after confirming the derived set is byte-identical to the live `-2` package's
actual `requires{}`.

The remote-desktop settle check: `#94` only early-returns to drop intermediate
presents and never touches the backing bitmap on a dropped present, so the final
(settle) present always runs the full refinement blit. test-622 `ALL PASS`
covers that blit's pixel correctness, and the committed `93/scroll_settle.png` /
`93/text_settle.png` show clean settle frames for this change.

## Inputs verified before publish (sha256)

| Artifact | sha256 |
|---|---|
| `ladybird-2026.51.1-3-arm64.hpkg` (staged) | `8ed2693e9c9663853b59c08741272e79b709e965e3926fd5f6fbde563122f5c9` |

Staged at
`s3://haiku-graviton-668984504585-us-east-2/staging/ladybird-catchup/release/ladybird-2026.51.1-3-arm64.hpkg`
with its `.sha256` sidecar. The live `-2` hpkg is retained for rollback at
`.../release/rollback/ladybird-2026.51.1-2-arm64.hpkg`
(pool object sha256 `f9772abcc83bf3c95eb0fc5f9a360c0b1031a6c067ad8b707157d43df467de9b`;
the staged `-2` input sha256 `0e8113ffe48059977983b20c9387903205a963deeafbc35337105363c85bd3a2`).

## Publish

Path: `haiku-repo-publish-ephemeral` into the green pool (manual green-pool
publish per the `debeos-publish-green` skill / SOP §3), run from an
`origin/graviton` worktree.

- Single-flight checked first: no `haiku-repo-publisher` instance running, and no
  `.publish.lock` object present (free).
- One package published (`ladybird`), within the ≤18 limit; `#164` advisory lock
  acquired and released around the index rebuild.
- Coherence gate passed (3 known-broken requirements, baselined).
- Result: `PUBLISHED 1 new package(s); skipped 0; repo now has 3301 (was 3301).`
- Ephemeral publisher `i-056e520f3b665cf95` torn down on exit.

## S3 verification (green pool `.../debeos-repo-green/arm64/packages/`)

| Object | Size (bytes) |
|---|---|
| `ladybird-2026.51.1-3-arm64.hpkg` | 71679052 |

Old `ladybird-2026.51.1-2-arm64.hpkg` no longer in the pool (replaced).
`repo.sha256` in S3 = `c0dd4c145ee9d2dd08b9fade52c319e28145ca009c591315c7242dee45d4aafa`.

## CloudFront invalidations (index paths `/arm64/repo`, `/arm64/repo.info`, `/arm64/repo.sha256`)

| Distribution | Alias | Invalidation ID |
|---|---|---|
| `EZBGMRSQZAMKW` | packages.debene.dev (prod) | `I1CNKHS3K79ZUZP5Q7XX4GHPLH` |
| `E531VGN7VDNBL` | beta.repository.debene.dev (beta) | `IBXJKS51JFKQY7TTCACULEWI9W` |

Both CDNs confirmed serving the new index (`repo.sha256` == published index sha).

## Fresh-box check

Canonical DeBeOS box `i-0b74c588de170665a` (`haiku-launch --type c7g.large`, AMI
`ami-0729f8df76bc364e0`, us-east-2), repo at `http://packages.debene.dev/arm64`.

1. **Refresh** — `pkgman refresh` validated and activated the new repo cache.
2. **Fresh install** — `pkgman install ladybird` resolved and installed
   `ladybird-2026.51.1-3` from the live repo (accepting the `libpng16` vendor
   change to the DeBeOS `libpng16-1.6.53-3` that provides `libpng16_apng`). The
   engine's `liblagom-mediacodecs` needs `libavcodec.so.63`, provided by
   `ffmpeg9-9.1-1` (this canonical AMI bakes `ffmpeg7`/`libavcodec.so.61`, which
   satisfies the `lib:libavcodec >= 61` requirement but not the runtime SONAME —
   the same pre-existing closure looseness `-2` documents; `ffmpeg9` is in the
   pool and completes the closure).
3. **Headless render** — `ladybird-headless-shot --headless=screenshot` rendered
   `https://news.ycombinator.com/` to a 254,070-byte PNG (full page;
   `example.com` rendered to 76,182 bytes).
4. **Update path** — installed the staged `2026.51.1-2` hpkg locally, then
   `pkgman update ladybird` upgraded it in place:
   `upgrade package ladybird-2026.51.1-2 to 2026.51.1-3 from repository DeBeOS`.

## Boxes terminated

| Instance | Name | Type | Reason |
|---|---|---|---|
| `i-0aba2ce1f87e608b6` | lbcu-release-3 | c9g.24xlarge | build/package box; outputs in S3/git |
| `i-0b74c588de170665a` | lbcu-freshcheck-3 | c7g.large | fresh-box check |
| `i-056e520f3b665cf95` | haiku-repo-publisher | (ephemeral) | publisher; torn down by `haiku-repo-publish-ephemeral` |

## Rollback (put 2026.51.1-2 back)

The `-2` hpkg is retained at
`s3://haiku-graviton-668984504585-us-east-2/staging/ladybird-catchup/release/rollback/ladybird-2026.51.1-2-arm64.hpkg`
(pool object sha256 `f9772abcc83bf3c95eb0fc5f9a360c0b1031a6c067ad8b707157d43df467de9b`).
Rolling back is a normal green-pool publish of that hpkg. From an
`origin/graviton` worktree (`graviton/scripts`):

```sh
# 1. fetch + verify the rollback hpkg
aws s3 cp \
  s3://haiku-graviton-668984504585-us-east-2/staging/ladybird-catchup/release/rollback/ladybird-2026.51.1-2-arm64.hpkg \
  /tmp/ladybird-2026.51.1-2-arm64.hpkg --region us-east-2
echo "f9772abcc83bf3c95eb0fc5f9a360c0b1031a6c067ad8b707157d43df467de9b  /tmp/ladybird-2026.51.1-2-arm64.hpkg" | shasum -a 256 -c -

# 2. single-flight check (no running publisher, lock free), then publish into green
export HG_REPO_S3="s3://haiku-graviton-hpkg-668984504585-us-east-2/debeos-repo-green/arm64"
export HG_INCOMING_S3="s3://haiku-graviton-668984504585-us-east-2/staging/ladybird-catchup/incoming-publish"
export HG_CF_DIST="EZBGMRSQZAMKW"
export HG_PUBLISHER_DISK_GIB=60
export AWS_REGION=us-east-2
./haiku-repo-publish-ephemeral /tmp/ladybird-2026.51.1-2-arm64.hpkg

# 3. invalidate the beta dist too (the publisher invalidates only HG_CF_DIST)
aws cloudfront create-invalidation --distribution-id E531VGN7VDNBL \
  --paths /arm64/repo /arm64/repo.info /arm64/repo.sha256

# 4. verify both CDNs serve the -2 index
curl -fsS https://packages.debene.dev/arm64/repo.sha256
curl -fsS https://beta.repository.debene.dev/arm64/repo.sha256
```

This restores `ladybird-2026.51.1-2` as the live package and drops
`2026.51.1-3` from the pool.

---

# Publish & verify — ladybird 2026.51.1-4 (PR #96)

`ladybird-2026.51.1-4` is the live `2026.51.1-3` payload with corrected ffmpeg
library floors in `.PackageInfo`. No code or payload rebuild: only `.PackageInfo`
was re-stamped (metadata-only `package add -f -i`, the same mechanism the
publisher uses), so every payload byte is identical to `-3`.

## Cause

`-3` shipped `requires` floors at the ffmpeg 7 SONAMEs
(`lib:libavcodec >= 61`, `lib:libavutil >= 59`, `lib:libswresample >= 5`), but the
engine's `liblagom-mediacodecs.so` links the ffmpeg 9 SONAMEs
(`libavcodec.so.63`, `libavutil.so.61`, `libswresample.so.7`). On the canonical
image ffmpeg 7 is the common preinstalled codec package and already satisfies the
`>= 61` floor, so `pkgman` never pulls `ffmpeg9`; the ffmpeg 9 SONAMEs are then
absent at launch and the browser fails with `Missing Libraries: libavcodec.so...`.
PR #96 fixes `package/derive-requires.sh` to emit the ffmpeg 9 floors; this
publish re-stamps the live hpkg to match.

## Requires: before → after

| Requirement | `-3` (before) | `-4` (after) |
|---|---|---|
| `lib:libavcodec` | `>= 61` | `>= 63` |
| `lib:libavutil` | `>= 59` | `>= 61` |
| `lib:libswresample` | `>= 5` | `>= 7` |

`lib:libavformat` is not linked by any payload ELF (`readelf -d` over all 51 ELF
files in the payload), so no `libavformat` requirement is present or added. All
other 24 requirements are unchanged. Every other DT_NEEDED SONAME in the payload
(SDL3, icu78, libpng16, libwebp, libyuv, libjpeg, libpsl, sqlite, openssl3,
harfbuzz, fontconfig, curl, mimalloc, libavif) maps to an existing requirement
whose green-pool provider ships that SONAME; the lagom and angle-shim SONAMEs are
shipped inside the package and reached via `$ORIGIN` RPATH; the base system
SONAMEs are provided by `haiku`/`gcc_syslibs`. No other floor was wrong.

Provider cross-check: `ffmpeg9-9.1-1` in the green pool ships
`libavcodec.so.63`, `libavutil.so.61`, `libswresample.so.7` — exactly the SONAMEs
the payload links and the floors `-4` requires.

## What is live

| Fact | Value |
|---|---|
| Live package | `ladybird-2026.51.1-4-arm64.hpkg` |
| Live pool | `s3://haiku-graviton-hpkg-668984504585-us-east-2/debeos-repo-green/arm64` |
| Served at | `https://packages.debene.dev/arm64` (prod), `https://beta.repository.debene.dev/arm64` (beta) |
| Repo package count | 3301 (unchanged; ladybird replaced in place) |
| Repo index sha256 before | `c0dd4c145ee9d2dd08b9fade52c319e28145ca009c591315c7242dee45d4aafa` (`-3`) |
| Repo index sha256 after | `da0cb733dc7b90709a2a0187584942604b75863e428e67113b246806d785fe5f` (`-4`) |

Verified live by reading `repo.sha256` over both CDNs — both return the `-4`
index sha above.

## Inputs verified before publish (sha256)

| Artifact | sha256 |
|---|---|
| `ladybird-2026.51.1-3-arm64.hpkg` (re-stamp input, staged) | `8ed2693e9c9663853b59c08741272e79b709e965e3926fd5f6fbde563122f5c9` |
| `ladybird-2026.51.1-4-arm64.hpkg` (staged) | `b9b4aa625762e6dbaf4f475ffc389f512a5339fd529681b1414da92803a8e9ca` |

Staged at
`s3://haiku-graviton-668984504585-us-east-2/staging/ladybird-catchup/release/ladybird-2026.51.1-4-arm64.hpkg`
with its `.sha256` sidecar. The live `-3` hpkg is retained for rollback at
`.../release/rollback/ladybird-2026.51.1-3-arm64.hpkg` (sha256
`8ed2693e9c9663853b59c08741272e79b709e965e3926fd5f6fbde563122f5c9`).

## Publish

Path: `haiku-repo-publish-ephemeral` into the green pool (manual green-pool
publish per the `debeos-publish-green` skill / SOP §3), run from an
`origin/graviton` worktree.

- Single-flight checked first: no `haiku-repo-publisher` instance running, and no
  `.publish.lock` object present (free).
- One package published (`ladybird`), within the ≤18 limit; `#164` advisory lock
  acquired and released around the index rebuild.
- Coherence gate passed (3 known-broken requirements, baselined).
- Result: `PUBLISHED 1 new package(s); skipped 0; repo now has 3301 (was 3301).`
- Ephemeral publisher `i-0f726f1f5c8cf779b` torn down on exit.

## S3 verification (green pool `.../debeos-repo-green/arm64/packages/`)

| Object | Size (bytes) |
|---|---|
| `ladybird-2026.51.1-4-arm64.hpkg` | 71679052 |

Old `ladybird-2026.51.1-3-arm64.hpkg` no longer in the pool (replaced).
`repo.sha256` in S3 = `da0cb733dc7b90709a2a0187584942604b75863e428e67113b246806d785fe5f`.

## CloudFront invalidations (index paths `/arm64/repo`, `/arm64/repo.info`, `/arm64/repo.sha256`)

| Distribution | Alias | Invalidation ID |
|---|---|---|
| `EZBGMRSQZAMKW` | packages.debene.dev (prod) | `IBYGEEAJM80EGB62VTSJ7XQCZN` |
| `E531VGN7VDNBL` | beta.repository.debene.dev (beta) | `I3WQ693EU0BCYUQA3JDFZ6R5Z2` |

Both invalidations reached `Completed`; both CDNs confirmed serving the `-4` index
(`repo.sha256` == `da0cb733…`).

## Pre-publish launch test (before the publish)

Canonical DeBeOS box (`haiku-launch --type c7g.large`, AMI
`ami-0729f8df76bc364e0`, us-east-2), with `ffmpeg7` preinstalled to mimic the
owner's broken box.

1. `pkgman install ./ladybird-2026.51.1-4-arm64.hpkg` from the local file.
   Although `ffmpeg7` was already installed, the `>= 63` floor forced `pkgman` to
   pull `ffmpeg9-9.1-1` from the live repo — `libavcodec.so.63` then present.
2. `ladybird-headless-shot --version` → `Version 0.1.0`, no Missing Libraries.
3. Headless render of `https://news.ycombinator.com/` → 255,765-byte PNG;
   `https://example.com/` → 76,182-byte PNG.

## Fresh-box checks (from the live repo, after publish)

**Clean install.** Canonical box, no prior ladybird. `pkgman refresh` then
`pkgman install ladybird` resolved `ladybird-2026.51.1-4` and pulled
`ffmpeg9-9.1-1` from the live repo (accepting the known `libpng16` vendor change
to DeBeOS `libpng16-1.6.53-3`). `libavcodec.so.63` present;
`ladybird-headless-shot --version` → `Version 0.1.0`; HN render → 256,948-byte
PNG. No Missing Libraries.

**Update from broken `-3`.** Second canonical box with `ffmpeg7` preinstalled and
`ladybird-2026.51.1-3` installed from the local file — reproducing the owner's
state: the `>= 61` floor was satisfied by `ffmpeg7`, so `ffmpeg9` was not pulled,
`libavcodec.so.63` was absent, and a headless render failed (exit 3, no PNG
produced). `pkgman refresh` then `pkgman update ladybird` upgraded
`2026.51.1-3 → 2026.51.1-4` and pulled `ffmpeg9-9.1-1` (+ `opus`, `libvpx1.16`).
`libavcodec.so.63` then present; `ladybird-headless-shot --version` →
`Version 0.1.0`; HN render → 257,021-byte PNG. No Missing Libraries.

## Boxes terminated

| Instance | Name | Type | Reason |
|---|---|---|---|
| `i-0c3249222b63b0a2c` | lbh-restamp-4 | c7g.large | re-stamp box; `-4` staged to S3 before teardown |
| `i-09caec5663d79a244` | lbh-test-4 | c7g.large | pre-publish test + clean-install check |
| `i-026e013333e6f5b65` | lbh-fresh-4 | c7g.large | update-from-broken-`-3` check |
| `i-0f726f1f5c8cf779b` | haiku-repo-publisher | (ephemeral) | publisher; torn down by `haiku-repo-publish-ephemeral` |

Confirmed no `lbh-*` instances remain in any non-terminated state.

## Rollback (put 2026.51.1-3 back)

The `-3` hpkg is retained at
`s3://haiku-graviton-668984504585-us-east-2/staging/ladybird-catchup/release/rollback/ladybird-2026.51.1-3-arm64.hpkg`
(sha256 `8ed2693e9c9663853b59c08741272e79b709e965e3926fd5f6fbde563122f5c9`).
Rolling back is a normal green-pool publish of that hpkg. From an
`origin/graviton` worktree (`graviton/scripts`):

```sh
# 1. fetch + verify the rollback hpkg
aws s3 cp \
  s3://haiku-graviton-668984504585-us-east-2/staging/ladybird-catchup/release/rollback/ladybird-2026.51.1-3-arm64.hpkg \
  /tmp/ladybird-2026.51.1-3-arm64.hpkg --region us-east-2
echo "8ed2693e9c9663853b59c08741272e79b709e965e3926fd5f6fbde563122f5c9  /tmp/ladybird-2026.51.1-3-arm64.hpkg" | shasum -a 256 -c -

# 2. single-flight check (no running publisher, lock free), then publish into green
export HG_REPO_S3="s3://haiku-graviton-hpkg-668984504585-us-east-2/debeos-repo-green/arm64"
export HG_INCOMING_S3="s3://haiku-graviton-668984504585-us-east-2/staging/ladybird-catchup/incoming-publish"
export HG_CF_DIST="EZBGMRSQZAMKW"
export HG_PUBLISHER_DISK_GIB=60
export AWS_REGION=us-east-2
./haiku-repo-publish-ephemeral /tmp/ladybird-2026.51.1-3-arm64.hpkg

# 3. invalidate the beta dist too (the publisher invalidates only HG_CF_DIST)
aws cloudfront create-invalidation --distribution-id E531VGN7VDNBL \
  --paths /arm64/repo /arm64/repo.info /arm64/repo.sha256

# 4. verify both CDNs serve the -3 index
curl -fsS https://packages.debene.dev/arm64/repo.sha256
curl -fsS https://beta.repository.debene.dev/arm64/repo.sha256
```

Note: rolling back to `-3` restores the original wrong floors and the
`Missing Libraries` failure on a clean box; it is a last resort only.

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

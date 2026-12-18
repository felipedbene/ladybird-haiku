<!-- Copyright (c) 2026 Amazon.com and Affiliates. -->
<!-- SPDX-License-Identifier: CC-BY-4.0 -->

# Part A — media dependency hpkgs (built on lbcu-media-1, DeBeOS arm64)

Refs #46. Built on i-04d4ef44a59c2740c (c9g.8xlarge, DeBeOS hrev59996), native
arm64, gcc 13.3.0 + binutils 2.41.

## Artifacts (staged to S3)
`s3://haiku-graviton-668984504585-us-east-2/staging/ladybird-catchup/media/`

| hpkg | bytes | sha256 |
|---|---|---|
| ffmpeg9-9.1-1-arm64.hpkg | 6600214 | ff6e1369165dd406f8bc5460580527e6d7333c957a687b3f5defcf5a6a1a4bc7 |
| libyuv-1994-1-arm64.hpkg | 303617 | ac5bb7577ed653225e5829eda2c51d5d5a3c7b024fb716b782348ec2f1554c7f |

## ffmpeg 9.1
Source: https://ffmpeg.org/releases/ffmpeg-9.1.tar.xz
Configure (avcodec + swresample only; no avformat — Ladybird demuxes itself):
```
./configure --prefix=$D --cc=gcc --enable-shared --disable-static \
  --disable-programs --disable-doc --disable-avformat --disable-avfilter \
  --disable-avdevice --disable-swscale --disable-encoders --disable-muxers \
  --disable-devices --enable-libopus --enable-libvpx --enable-libdav1d --enable-zlib
```
External libraries enabled: `libdav1d  libvpx  libopus  zlib`.
Built SONAMEs: `libavcodec.so.63.24.100`, `libavutil.so.61.19.100`,
`libswresample.so.7.6.100`. make -j32 finished `LD libavcodec/libavcodec.so.63`.

Installed `libavcodec.so.63` NEEDED (confirms it links the repo codecs):
```
libswresample.so.7  libavutil.so.61  libvpx.so.12  libdav1d.so.7  libopus.so.0
```

## libyuv
Source: https://chromium.googlesource.com/libyuv/libyuv (main, README.chromium
Version 1994; vcpkg pins 1916 — API-compatible, built HEAD as gitiles exposes
no 1916 tarball; exact-pin rebuild is a follow-up if required).
Built with CMake/Ninja `yuv_shared` → `libyuv.so` (SONAME `libyuv.so`,
unversioned). NEEDED: libstdc++.so.6, libgcc_s.so.1, libroot.so.

## Repo-provided deps (NOT packaged here; required at runtime)
`opus` (lib:libopus), `libvpx1.16` (lib:libvpx.so.12), `dav1d` (lib:libdav1d.so.7)
are already in the DeBeOS arm64 repo. ffmpeg9 was built against their `_devel`
and `requires` them; build hosts `pkgman install opus_devel libvpx1.16_devel
dav1d_devel`.

## Smoke test
`pkgman install ./ffmpeg9-*.hpkg ./libyuv-*.hpkg` succeeded with all requires
resolved against the repo; `/boot/system/lib/libavcodec.so.63`,
`libswresample.so.7`, `libyuv.so` activated.

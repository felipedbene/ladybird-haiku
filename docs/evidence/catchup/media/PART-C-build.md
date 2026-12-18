<!-- Copyright (c) 2026 Amazon.com and Affiliates. -->
<!-- SPDX-License-Identifier: CC-BY-4.0 -->

# Part C — ffmpeg 9 devel packages + media rebuild against v9 (lbcu-media-2)

Refs #46. Built native arm64 on `lbcu-media-2` (i-0eb087d37ae92061c,
c9g.24xlarge, DeBeOS hrev59996), launched from core's M2 warm AMI
`ami-0a72b4fcbd80342e6` (`/boot/home/lb/build-core` = core's headless tree at
upstream `e73588885f`).

## Blocking request from core: resolve the ffmpeg version skew

Core compiled `LibMediaCodecs` against the lbdeps ffmpeg **n7.1** headers
(`libavcodec` SONAME 61) as a stopgap while the ffmpeg9 hpkg (runtime-only)
shipped the avcodec **63** runtime — a header/runtime ABI skew. Part C removes
it.

### ffmpeg 9.1 built and installed over the lbdeps prefix
`ffmpeg-9.1` configured avcodec + swresample only (no avformat — Ladybird
demuxes itself), `--enable-libopus --enable-libvpx --enable-libdav1d
--enable-zlib`, installed into `/boot/home/lbdeps`:

```
/boot/home/lbdeps/lib/pkgconfig/libavcodec.pc  Version: 63.24.100
/boot/home/lbdeps/lib/libavcodec.so -> libavcodec.so.63.24.100
```

### Four packages built and staged
`package/build-media-deps.sh` now emits the devel packages alongside the
runtime ones. `realname()` follows the unversioned `$stem.so` symlink so the
leftover ffmpeg7 `libavcodec.so.61` beside the new `libavcodec.so.63` cannot be
mis-packaged.

Staged to `s3://haiku-graviton-668984504585-us-east-2/staging/ladybird-catchup/media/`
(see `MANIFEST-devel.txt`):

| hpkg | bytes | sha256 |
|---|---|---|
| ffmpeg9-9.1-1-arm64.hpkg | 6598666 | fe75eae191d38f5bf14ca4f0b25c14f2b39027d29254e3dda9893eb22e0ac43e |
| ffmpeg9_devel-9.1-1-arm64.hpkg | 259129 | 83a8bf99b849757dd6ef699764cbf08fb990ec70ab0d5a2a0f089966229fbfec |
| libyuv-1994-1-arm64.hpkg | 341783 | 4917656c63c85a5e1d13b0720c1f0a696266d5ec5f319203e1f23efe3f609b2f |
| libyuv_devel-1994-1-arm64.hpkg | 94986 | d98e4c08d4f02b56e7ea577b0764b8d18a8fe7a5546805ba42ed621058548c89 |

`ffmpeg9_devel` provides `devel:libavcodec = 63.24.100`, `devel:libavutil =
61.19.100`, `devel:libswresample = 7.6.100`; it ships the headers, the
pkg-config files (including the `-ladybird` module alias Ladybird's FindFFmpeg
uses) and the v9 link-time symlinks, and `requires` `ffmpeg9`, `opus_devel`,
`libvpx1.16_devel`, `dav1d_devel`, `zlib_devel`. `libyuv_devel` is headers-only
(libyuv's SONAME is the unversioned `libyuv.so` the runtime package ships).

All four `pkgman install`ed on the box, requires resolved against the DeBeOS
repo.

## Media stack rebuilt against ffmpeg v9 — skew removed

After re-pointing `build-core` at the v9 headers, `LibMediaCodecs` relinked
against the avcodec 63 ABI:

```
$ readelf -d lib/liblagom-mediacodecs.so | grep NEEDED
  NEEDED  libavcodec.so.63
  NEEDED  libavutil.so.61
  NEEDED  libswresample.so.7
```

The header skew core reported is resolved: the decode glue now compiles and
links against the same v9 ABI that loads at runtime.

## Audio backend (my rewritten patch) compiles and links

`recipe/patches/ladybird-audio-haiku.patch` (and the processes group's
`ladybird-services-haiku.patch` Haiku no-op `RendererSandbox` stub) re-applied
clean on pristine `e73588885f`, then `AudioServer` built with
`LADYBIRD_AUDIO_BACKEND=HAIKU`:

```
$ ls -la bin/ladybird-audio
-rwxr-xr-x 500456 bin/ladybird-audio
$ nm -C bin/ladybird-audio | grep PlaybackStreamHaiku
  T Audio::PlaybackStreamHaiku::set_volume(double)
  t Audio::PlaybackStreamHaiku::set_on_output_lost(AK::Function<void ()>)
$ strings bin/ladybird-audio | grep "Haiku Media Kit"
  Haiku Media Kit
```

The `BSoundPlayer` backend in the `Services/AudioServer` layout (the Part A/B
rewrite) compiles and links into the AudioServer binary on the new audio stack.

## Not completed in the time box (honest status)

- **VideoDecoderServer (`bin/ladybird-video`) full link**: its Rust component
  made the link step exceed the per-command deadline repeatedly; `LibMediaCodecs`
  (which it links) is proven against v9 above, but the server binary did not
  finish linking in this window.
- **WebContent + GUI build and a real-screen audio/video playback test**:
  not completed. Note that true audio *audibility* cannot be verified on a
  headless Graviton EC2 box — there is no audio hardware for `BSoundPlayer`/the
  media_server mixer to open; audibility verification needs a real DeBeOS
  desktop with a sound device. The video-playback-to-a-frame check needs the
  WebContent + VideoDecoderServer build to finish first.

These are the remaining items on #46's "Done when"; the version-skew unblock
core asked for, the four packages and the AudioServer compile are done.

# wg:release — revision 8 release candidate (issue #49)

Branch: catchup/release (from origin/catchup/2026.51.1)
Box: lbcu-release-1 = i-0c3e6edc0d6618f93 (c9g.24xlarge, us-east-2, RUNNING)

## Progress
- [x] Launched box from Warm AMI #2 ami-0a72b4fcbd80342e6
- [x] Installed ffmpeg9/ffmpeg9_devel + libyuv/libyuv_devel from s3 media staging
- [x] Patch stack applies: core,services,wasm,audio,net,webrtc(#84),ui(+#80),622,permissions,notifications,session,pip,passkeys
- [x] Recipe/patch fixes (see PR):
      1. phase_pc prefers ffmpeg9 pool pkg over from-source ffmpeg7 lbdeps shims
      2. phase_lbpatch git-clean untracked leftovers so UI patch re-applies on reused box
      3. ladybird-net-haiku.patch: drop redundant dns.rs AI_CANONNAME hunk (dup of core)
      4. ladybird-haiku-ui-notifications.patch: rebase MessageReceived hunk onto #80 bare handler
- [ ] run-wall-build.sh (pc configure build pdfjs wasmjit) HAIKU_UI=ON into build-rev8, JOBS=88 — RUNNING detached
- [ ] Bump package rev 8, build hpkg, stage to s3 release/ + sha256
- [ ] Rollback: stage live rev7 hpkg to release/rollback/ + sha256
- [ ] Smoke on desktop; screenshots
- [ ] Warm AMI #4 -> s3 release/WARM_AMI

Next: monitor build sentinels under /boot/home/wall-logs-rev8/.

## Coordinator steer (2026-12-18): WebRTC #84 merged into catchup/2026.51.1
- Merged origin/catchup/2026.51.1 (adds ladybird-webrtc-haiku.patch + vendored nix 0.26.4) into catchup/release.
- phase_build now builds + asserts WebRTCClient (libexec/ladybird-webrtc).
- CameraServer (default helper set) builds via libyuv_devel + ffmpeg9_devel (installed).
- Rebuilt from a fresh build-rev8 (build was only ~8% in).

## Build progress (2026-12-18 ~18:46 GMT)
- lbpatch/pc/configure OK; ffmpeg9 resolved (/boot/system/develop/lib/libavcodec.so, avcodec.so.63).
- Full stack incl. webrtc applies clean. Build at ~1024/2508, compiling libweb_rust (single-threaded rustc on Haiku); no errors.
- Rollback staged: ladybird-0~git90998c5d-9-arm64.hpkg (the CURRENTLY LIVE build = revision 9 at old pin git90998c5d; brief said rev7, live verified rev9) sha256 966404307fff3777984f530d0514a75679607f5449ba048d4ca28491fbaf7dcd at s3 .../release/rollback/.

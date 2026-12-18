# wg:release — revision 8 release candidate (issue #49) — RESULT

Branch: catchup/release. PR: #85 (into catchup/2026.51.1). Box: i-0c3e6edc0d6618f93 (RUNNING).

## Result: RC BUILT, PACKAGED and STAGED (not published, not merged — per brief).

Full 2026.51.1 stack built HAIKU_UI=ON into /boot/home/lb/build-rev8, ninja 2508/2508:
core, services, wasm, audio, net, **webrtc (#84)**, ui (+chrome-fix #80), 622,
permissions, notifications, session, pip, passkeys, **extensions (#75)**.
Binaries: bin/ladybird + all helpers (ladybird-render/gpu/net/image/driver/hub/probe/
audio/video/media/**camera**/**webrtc**) + headless-shot. ffmpeg9 linked
(libavcodec.so.63/libavutil.so.61/libswresample.so.7 -> ffmpeg9; libyuv.so -> libyuv).

## Artifacts in S3 (s3://haiku-graviton-668984504585-us-east-2/staging/ladybird-catchup/release/)
- ladybird-0~gite7358888-8-arm64.hpkg  sha256 849406a3ce6066765e5552a53294de86dd0e4c33b571ac885b34ccb8cf1f35fb
- ffmpeg9-9.1-1-arm64.hpkg              sha256 fe75eae191d38f5bf14ca4f0b25c14f2b39027d29254e3dda9893eb22e0ac43e
- libyuv-1994-1-arm64.hpkg              sha256 4917656c63c85a5e1d13b0720c1f0a696266d5ec5f319203e1f23efe3f609b2f
- ffmpeg9_devel / libyuv_devel          (staged; sha256 in release.sha256)
- rollback/ladybird-0~git90998c5d-9-arm64.hpkg sha256 966404307fff3777984f530d0514a75679607f5449ba048d4ca28491fbaf7dcd
  (= CURRENTLY LIVE build, revision 9 at old pin; brief said rev7, live verified rev9)
- WARM_AMI = ami-0793ad298a106acca (Warm AMI #4, lbcu-warm-rev8-rc-20261218-141035, --no-reboot)

## Build/patch fixes (PR #85)
1. phase_pc: prefer ffmpeg9 pool pkg; remove stale lbdeps ffmpeg7 .pc + libs/headers (else links ffmpeg7).
2. phase_lbpatch: git clean untracked leftovers (UI/Haiku) so UI patch re-applies on reused box.
3. ladybird-net-haiku.patch: drop redundant dns.rs AI_CANONNAME hunk (dup of core).
4. ladybird-haiku-ui-notifications.patch: rebase MessageReceived hunk onto #80 bare handler.
5. ladybird-webrtc-haiku.patch: drop redundant helper_processes hunk (WebRTCClient already in set on clean tree).
6. recipe+package: handle 2026.51.1 lowercase 'ladybird' chrome binary.    [committed; push blocked by GitHub 503]
7. ladybird-haiku-ui-extensions.patch: URL::about("extensions") -> URL::Parser::basic_parse("about:extensions"). [committed; push blocked by GitHub 503]
   pdf.js 5.6.205 download from github failed (outage); reused identical pinned bundle from build-599 (operator step).

## Smoke (headless-shot, rev8)
- https://news.ycombinator.com/ renders full front page (hn-rev8.png) — confirms #71 net fix (not blank).
- PDF via bundled pdf.js viewer loads without WebContent crash (pdf-rev8.png).

## Remaining (box left RUNNING for these)
- Full GUI desktop smoke (TARGET_SCREEN=10900, rdcapture): address bar #80 R1, bookmarks bar #80 R2,
  <video> playback, PiP pop-out, notification permission prompt, uBlock Origin .xpi install + about:extensions.
- Push of fixes 6-7 + screenshots (blocked by GitHub 503 outage — commits are local).
- #622 release-gate measurement (bytes/keystroke, bytes/scroll) + test-622 on the rev8 tree.

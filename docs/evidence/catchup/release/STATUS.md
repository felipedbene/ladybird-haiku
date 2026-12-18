# wg:release — release-2 (issue #49): BeOS icon, OUTPUT_NAME, version 2026.51.1-1

Branch: catchup/release-2. PR: #86 (into catchup/2026.51.1). Box: i-0c3e6edc0d6618f93 (RUNNING).

## Result
- (A) Icon: merged origin/main; BeOS HVIF icon (#41) ported into recipe/patches/ladybird-haiku-ui.patch
  (Ladybird.rdef vector_icon, 62->91 lines) + icon/ files. Binary carries BEOS:ICON (VICN 1495 B) + APP_SIG.
- (A) Version: ladybird-2026.51.1-1-arm64.hpkg. PROVEN to supersede live 0~git90998c5d-9 on the box:
  `pkgman` => "upgrade package ladybird-0~git90998c5d-9 to 2026.51.1-1 ... Changes applied".
  Issue #49 title/body updated from "revision 8".
- (B) OUTPUT_NAME "Ladybird" pinned on the ladybird target (recipe/patches/ladybird-haiku-ui.patch);
  build emits bin/Ladybird directly; PR #85 lowercase normalization dropped from phase_build + build-package.sh.
- pdf.js 5.6.205 dist zip mirrored to s3 .../release/; install-pdfjs.sh falls back to it (sha512 verified).

## Artifacts in S3 (.../staging/ladybird-catchup/release/)
- ladybird-2026.51.1-1-arm64.hpkg  sha256 f1bab143e3dc1e7fb22031fdbb4a4f9d5ee2df382fc0d70eb4b89292ac5d437d
- pdfjs-5.6.205-dist.zip (mirror, sha512 verified)
- (unchanged from release-1) ffmpeg9/ffmpeg9_devel/libyuv/libyuv_devel, rollback/ rev9, WARM_AMI

## Smoke (native desktop, TARGET_SCREEN=10900, --temporary-profile, rdcapture.py) -- 9/11
- smoke-hn-rendered.png: live HN renders in chrome; address bar shows URL (#80 R1); bookmarks bar on fresh profile (#80 R2); Extensions menu (#75).
- smoke-pdf.png: PDF opens inline (pdf.js viewer toolbar, "Dummy PDF file").
- smoke-video.png: HTML5 <video> PLAYING (ffmpeg9 decode), real frame + controls at 00:05/00:06.
- smoke-notif-prompt.png: notification permission prompt ("...wants to send you notifications", Allow/Never allow).
- smoke-extensions.png: about:extensions page (#75) with "Install from file..." UI.
- smoke-ublock-listed.png: uBlock Origin 1.77.4 signed .xpi loaded via --load-extension; uO toolbar icon active.
- Icon: BEOS:ICON on bin/Ladybird (listres), new BeOS tile+ladybug+globe.

## Not captured (box left running for a follow-up)
- PiP pop-out: ladybird-haiku-ui-pip.patch compiles into the build, but PiP is triggered by the video
  right-click context menu and rdcapture has no secondary-click workload.
- uBlock ad-block before/after + about:extensions listing: uBlock loads and its toolbar icon is active, but
  (1) the d3ward adblock tester is archived (no live score), and (2) --load-extension side-loads, so
  about:extensions (which lists profile-installed extensions) shows none. A clean demo needs the
  "Install from file..." GUI flow (file picker) + a live ad page.
- #622 byte measurement: owned by a separate group on another box (per coordinator).

---

## #622 release gate (from PR #87)

# gate-622 STATUS — DONE
Result: FAIL. new-ON exceeds rev9 baseline on both metrics (scroll 660KB vs 302KB/notch; key 424KB vs 3.8KB).
No visual artifacts. See 622-gate.md + 622/*.png. Boxes terminated at end.

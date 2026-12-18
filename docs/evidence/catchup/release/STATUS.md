# wg:release — revision 8 release candidate (issue #49)

Branch: catchup/release (from origin/catchup/2026.51.1)

## Scope
Build revision 8 release candidate from the full catch-up stack (core, services,
wasm, audio, net, ui +#80 chrome-fix, 622, permissions, notifications, session,
pip, passkeys). Extensions (#75) and WebRTC (#69) land later; built without them.
Do NOT publish and do NOT merge to main in this run — produce the RC only.

## Progress
- [x] Launched lbcu-release-1 i-0c3e6edc0d6618f93 from Warm AMI #2 ami-0a72b4fcbd80342e6 (c9g.24xlarge, --disk 300, us-east-2)
- [ ] Check out catchup/2026.51.1 on box; lb tree at e73588885f
- [ ] Install libyuv_devel + ffmpeg9_devel from s3 media staging
- [ ] run-wall-build.sh all (HAIKU_UI=ON) into build-rev8, JOBS for 96 vCPU, detached (setsid)
- [ ] Fix build breaks (#80 first compile)
- [ ] Bump package to rev 8, build hpkg, stage to s3 release/ with sha256
- [ ] Download live rev7 hpkg from green repo -> stage to release/rollback/
- [ ] Smoke on desktop (addr bar #80 R1, bookmarks bar #80 R2, HN, PDF, video, PiP, notif prompt)
- [ ] Warm AMI #4 (no reboot) lbcu-warm-rev8-rc-<ts> -> s3 release/WARM_AMI

## Box
- lbcu-release-1 = i-0c3e6edc0d6618f93 (RUNNING, left running at end)

Next: wait for boot, checkout + detach build.

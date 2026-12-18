# Extensions (issue #51) — status (WIP: building on box)

Box: i-0961288f14d233b29 (lbcu-extensions-1, c9g.8xlarge, us-east-2) — running, mine.

## In progress
- Full slot stack (ui, 622, permissions, notifications, session, pip, passkeys) applied cleanly
  to /boot/home/lb; extensions additions applied on top via stable-anchor edits (the committed
  patch's hunks were cut against the session-1 stack and no longer matched after passkeys/
  notifications/session shifted context — being regenerated from the real built tree).
- `ninja -j90 ladybird` building in /boot/home/lb/build-core.

## Next
- On green build: regenerate recipe/patches/ladybird-haiku-ui-extensions.patch from the box
  git diff so it applies on the current full stack; verify git apply --check; commit; push.
- uBlock Origin proof on the real desktop (signed .xpi install, ads blocked, before/after).
- Terminate box.

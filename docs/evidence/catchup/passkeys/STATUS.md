# Passkeys (issue #52) — work group status

Branch: `catchup/feat-passkeys` → PR target `catchup/2026.51.1`.
Box: `lbcu-passkeys-1` i-06c5dd0025339454f (c9g.8xlarge, us-east-2).
Patch: `recipe/patches/ladybird-haiku-ui-passkeys.patch` (OPTIONAL_PATCHES slot 5 "passkeys").

## Result: partial (built + patch verified; live prompt screenshot blocked, see below)

## Done
- Mapped the engine WebAuthn contract at tag `e73588885f` (upstream 2026.51.1):
  six view hooks drive one ceremony per view — `on_request_passkey_choice`,
  `on_request_security_key_prompt`, `on_update_phone_prompt`, `on_request_pin`,
  `on_show_passkey_message`, `on_dismiss_passkey_prompt` (types in
  `Libraries/LibWebView/PasskeyPrompts.h`).
- Authored the Haiku chrome passkey prompt wired to all six hooks, stacked after
  permissions (slot 1) and pip (slot 4):
  - `UI/Haiku/PasskeyUI.h` — pure enum→label/body helpers (shared Core/window).
  - `UI/Haiku/PasskeyWindow.{h,cpp}` — the window-thread floating prompt, one
    instance reused across the steps of a ceremony: choice list, security-key +
    hybrid-QR step (QR drawn from the engine's module bytes into a BBitmap),
    PIN step (with new-PIN confirm + minimum length), terminal message.
  - `UI/Haiku/Tab.{cpp,h}` — wires the six Core-thread hooks, marshals each step
    to the window as a BMessage, settles the parked callback on reply; a per-step
    serial drops an answer the user gives after the engine moved the ceremony on.
  - `UI/Haiku/BrowserWindow.{cpp,h}`, `UI/Haiku/Messages.h` — Core↔window routing
    and message codes (namespace byte `z`).
- Build: `ninja ladybird` → **1803/1803, linked `bin/ladybird`** on real Haiku
  arm64 (hrev59996, clang 21.1.8). See `build.txt`.
- Patch: generated with `git diff` on top of the permissions+pip commit;
  `git apply --check` on that base → **APPLY_CHECK_OK**. 9 files, 908 insertions.

## Transport finding (decisive, from engine source)
Haiku, this engine build, has **no WebAuthn transport**:
- `PlatformAuthenticatorBackend::create()` returns `{}` — no browser-kept passkey
  store (`PlatformAuthenticatorBackend.cpp`, `#if !defined(AK_OS_MACOS) &&
  !defined(AK_OS_LINUX)`, FIXME "keep the credentials with the platform of the
  other systems").
- `BluetoothAdvertScanner::is_supported()` is `false` → `HybridSession::is_supported()`
  false → `can_use_security_keys()` false. **No hybrid/QR path**; the scope-2 BLE
  advert scanning has no Haiku implementation (no `BluetoothAdvertScannerHaiku`).
- No `FidoHIDDevice` for Haiku (USB security keys: `FidoHIDDeviceLinux` only).
  Platform authenticator: unsupported (the null `create()` above).

Consequence: a real `navigator.credentials.create()/get()` terminates at
`on_show_passkey_message` / `on_dismiss_passkey_prompt`; it never reaches the
interactive choice/QR/PIN prompt on Haiku today. The security-key, QR and PIN
steps are wired and rendered in full so the prompt is complete the moment a
transport lands (a future `BluetoothAdvertScannerHaiku` or a Haiku
`PlatformAuthenticatorBackend`).

## Open evidence gap: live prompt screenshot
Not captured, for three compounding reasons:
1. The remote desktop screen (loopback :10900) was not up; it needs a box reboot
   to appear on this AMI.
2. `rdcapture.py` is a capture/measurement client with no input injection, so it
   cannot supply the transient user-gesture a WebAuthn ceremony requires to begin.
3. Even with 1 and 2 solved, Haiku has no transport, so the ceremony ends at a
   "not supported" message rather than the interactive prompt.
A faked screenshot was deliberately not produced. When a transport lands, the
choice/QR/PIN steps become reachable and screenshottable end-to-end on webauthn.io.

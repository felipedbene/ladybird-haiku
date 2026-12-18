# Passkeys (issue #52) — work group status

Branch: `catchup/feat-passkeys` → PR target `catchup/2026.51.1`.
Box: `lbcu-passkeys-1` i-06c5dd0025339454f (c9g.8xlarge, us-east-2).

## Done
- Investigated the engine WebAuthn contract at tag `e73588885f` (upstream 2026.51.1).
  Six view hooks drive one ceremony per view: `on_request_passkey_choice`,
  `on_request_security_key_prompt`, `on_update_phone_prompt`, `on_request_pin`,
  `on_show_passkey_message`, `on_dismiss_passkey_prompt` (types in
  `Libraries/LibWebView/PasskeyPrompts.h`).
- Authored the Haiku chrome passkey prompt wired to all six hooks, stacked after
  permissions (slot 1) and pip (slot 4):
  - New `UI/Haiku/PasskeyUI.h` — pure enum→label/body helpers.
  - New `UI/Haiku/PasskeyWindow.{h,cpp}` — the window-thread floating prompt
    (choice list, security-key + QR step, PIN step, terminal message), reused
    across the steps of one ceremony; renders the hybrid QR from the engine's
    module bytes.
  - `UI/Haiku/Tab.{cpp,h}` — wires the six Core-thread hooks, marshals each step
    to the window as a `BMessage`, settles the parked callback on reply (serial
    guards a superseded step).
  - `UI/Haiku/BrowserWindow.{cpp,h}`, `UI/Haiku/Messages.h` — Core↔window message
    codes (namespace byte `z`) and routing.

## Transport finding (decisive, from engine source)
On Haiku this build has **no WebAuthn transport**:
- `PlatformAuthenticatorBackend::create()` returns `{}` (no browser-kept passkey
  store) — `PlatformAuthenticatorBackend.cpp`, `#if !defined(AK_OS_MACOS) &&
  !defined(AK_OS_LINUX)`, FIXME "keep the credentials with the platform of the
  other systems".
- `BluetoothAdvertScanner::is_supported()` returns `false` → `HybridSession::is_supported()`
  false → `can_use_security_keys()` false (no hybrid/QR).
- No `FidoHIDDevice` implementation for Haiku (USB security keys Linux-only).

So end-to-end credential creation cannot complete on Haiku today; the engine
surfaces `on_show_passkey_message` / `on_dismiss_passkey_prompt`. The prompt is
wired in full (QR/security-key/PIN steps included) so it is complete the moment
a transport lands.

## Next
- Finish the incremental build on the box, fix any compile errors.
- Capture prompt screenshots on the real desktop (webauthn.io ceremony).
- Generate `recipe/patches/ladybird-haiku-ui-passkeys.patch` (slot 5) via
  `git diff` on top of permissions+pip; `git apply --check` it over the earlier
  slots; open PR into `catchup/2026.51.1`.

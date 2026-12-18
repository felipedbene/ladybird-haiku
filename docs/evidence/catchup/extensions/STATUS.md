# Extensions (issue #51) — status

Box: i-0961288f14d233b29 (lbcu-extensions-1, c9g.8xlarge, us-east-2) — LEFT RUNNING. AWS
credentials were expired in this session (Midway default profile 401; palisade profile
RequestExpired), so the box was unreachable for SSM/EICE, the Haiku build, and the GUI
proof. The box must be reached and terminated by a session with valid credentials.

## Done
- Patch `recipe/patches/ladybird-haiku-ui-extensions.patch` (slot 6, already reserved in
  `recipe/scripts/run-wall-build.sh` OPTIONAL_PATCHES). `git apply --check` passes on top of
  the full slot stack present on `catchup/2026.51.1`: `ladybird-haiku-ui.patch`,
  `ladybird-622.patch`, `ladybird-haiku-ui-permissions.patch`, `ladybird-haiku-ui-pip.patch`.
- Scope implemented (chrome only; the WebExtensions runtime — the Rust `web_extensions`
  crate, `ExtensionRegistry`, Mozilla signature verification, webRequest/DNR/content scripts —
  is already compiled into `liblagom-webview` by the engine build, so content blocking works
  regardless of chrome):
  - Install flow: `Extensions > Install Extension from File…` → `BFilePanel` → engine
    `begin_extension_install` (signed `.xpi`; unsigned refused by the engine unless opted in),
    with a BAlert install prompt and an optional-permission BAlert.
  - `about:extensions`: `Extensions > Manage Extensions` → `URL::about("extensions"sv)`.
  - Toolbar buttons: `ExtensionToolbar`, one button per loaded browser-action extension,
    rebuilt from a `kMsgExtListChanged` the Core thread pushes; a click invokes the extension
    action / opens its popup via `open_extension_popup`.
  - Notices: engine notices shown as informational BAlerts.
- Files: new `ExtensionMessages.h`, `ExtensionToolbar.{h,cpp}`, `ExtensionSupport.cpp` under
  `UI/Haiku/`; additive hunks to `Application.h`, `CMakeLists.txt`, `BrowserWindow.{h,cpp}`.
  No edits to `ladybird-haiku-ui.patch` or any other group's files.

## NOT done (blocked on AWS creds → box)
- Haiku build of the patched tree (no ninja tail).
- GUI proof: uBlock Origin installs from its signed `.xpi` and blocks ads on a test page
  (before/after screenshots). This is the issue's "Done when"; it is unmet.
- The C++ is UNVERIFIED by compiler. The engine-side signatures used by `ExtensionSupport.cpp`
  (the `show_extension_*` / `choose_extension_to_install` / `extensions_did_change` virtual
  overrides, `begin_extension_install`, `answer_extension_install`,
  `answer_extension_permission_prompt`, `open_extension_popup`, `extension_registry()`, and the
  `Extension` / `ExtensionInstallPrompt` / `ExtensionPermissionPrompt` accessors) were read from
  the engine headers by the prior run on the box but could not be re-checked against a compile
  here. If a signature drifted at the 2026.51.1 tag, the override declarations in `Application.h`
  are where the build will fail first.

## Next step for a credentialed session
1. `git apply --check` already green; launch/attach box i-0961288f14d233b29.
2. `recipe/scripts/run-wall-build.sh` with all slot patches; fix any signature drift.
3. Fresh profile, `TARGET_SCREEN=10900`, install uBlock `.xpi`, capture before/after on a test
   ad page with `rdcapture.py`; drop screenshots here.
4. Terminate the box.

## Out of scope (request to chrome group)
- A visible floating browser-action popover needs a `WebViewBridge` flag
  (`m_is_extension_popup` has no external setter) in `ladybird-haiku-ui.patch`. The engine's
  base `create_extension_popup` already returns a working headless popup, so the extension
  action runs and ad-blocking works without it; only the visible popover UI needs the flag.

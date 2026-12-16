# Issue #14 — geolocation + permission prompts (native Haiku chrome)

Evidence for the fix that wires `navigator.geolocation` to a native allow/deny prompt
on the Haiku front end. Captured on a c9g.8xlarge Graviton builder (AMI
`ami-08d98825dd913c94c`) running the native `Ladybird` chrome under the remote
app_server, package revision stack at Ladybird `90998c5d` + `ladybird-haiku.patch` +
`ladybird-haiku-ui.patch` + `ladybird-622.patch`.

## Root cause

`navigator.geolocation` failed silently. The chain:

| Layer | Behavior before the fix |
|---|---|
| `Core::GeolocationProvider::is_available()` | `false` on Haiku — no UI registered a provider (Qt registers `GeolocationProviderQt`; Haiku registered none). |
| `WebView::Settings` | `geolocation_enabled` is ANDed with `is_available()`, so it was forced `false` regardless of configuration. |
| `ViewImplementation::send_geolocation_emulated_position` | With geolocation disabled, pushes an emulated `PermissionDenied` to each page. |
| `LibWeb` `Geolocation::acquire_a_position` | Reads the emulated data first and returns `PERMISSION_DENIED` before any chrome hook runs. |

The unwired `on_request_geolocation_position` family was therefore never reached.

## Fix (UI/Haiku only; no engine changes)

- `UI/Haiku/GeolocationProviderHaiku.{h,cpp}` — a `Core::GeolocationProvider` that reports
  itself available and, on each request, shows a native allow/deny `BAlert`. The reply is
  routed from the `BApplication` back to the Core thread, where the stored success/error
  callback is invoked.
- `UI/Haiku/main.cpp` — registers the provider and enables geolocation for the chrome, so
  the engine routes requests to the provider instead of answering with an emulated denial.
- `UI/Haiku/Dialogs.{cpp,h}`, `UI/Haiku/Messages.h`, `UI/Haiku/Application.cpp` — the
  `show_geolocation` BAlert, its reply message, and the `BApplication` handler that hands the
  answer to the Core thread.

Haiku exposes no location sensor, and the engine's native-provider success path
(`acquire_position_from_page`) is an upstream FIXME that discards the coordinates a provider
returns. A granted request therefore reports `POSITION_UNAVAILABLE` rather than a fabricated
position; a denial reports `PERMISSION_DENIED`. Every request ends in exactly one page
callback, so a page never hangs.

## Behavior verified

| # | Screenshot | Action | Result |
|---|---|---|---|
| 1 | `01-permission-prompt.png` | `getCurrentPosition()` on a visible document | Native "A site wants to use your location." prompt with Deny / Allow |
| 2 | `02-deny-permission-denied.png` | Deny | `getCurrentPosition` error `code=1 (PERMISSION_DENIED)` |
| 3 | `03-allow-position-unavailable.png` | Allow (one-shot) | error `code=2 (POSITION_UNAVAILABLE)` |
| 4 | `04-watch-and-clearwatch.png` | Allow (`watchPosition`), then `clearWatch` | error `code=2 (POSITION_UNAVAILABLE)`; `clearWatch` honored (panel dismissed) |

Reproduction pages: `geo-oneshot.html`, `geo-watch.html`. Geolocation requires a secure
context, so the pages were served over `http://127.0.0.1:8137/` (loopback, a secure context);
`file://` is also secure in Ladybird. The request is deferred to `visibilitychange` because
the engine only acquires a position for a visible document.

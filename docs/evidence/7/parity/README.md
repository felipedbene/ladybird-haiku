<!-- Copyright (c) 2026 Amazon.com and Affiliates. -->
<!-- SPDX-License-Identifier: CC-BY-4.0 -->

# Parity track evidence (#7, P2 last bullet)

Scope: extensions, sync, autofill/passwords, reader mode, translate, PDF viewer
(profiles/incognito are a different track). Built on a c9g.8xlarge DeBeOS/Haiku
builder from the canonical AMI; ninja reported `[2113/2113]` for
`ladybird WebContent WebDriver headless-shot`.

## PDF viewer — implemented (bundle the engine's pdf.js viewer)

The engine already renders PDFs inline with the Mozilla pdf.js viewer:
`Libraries/LibWeb/DOM/DocumentLoading.cpp` routes `application/pdf` / `text/pdf`
to `load_pdf_document()`, which loads
`resource://ladybird/pdfjs/web/viewer.html` with `MUST(...)`.

Upstream fetches those assets through the vcpkg overlay-port
`Meta/CMake/vcpkg/overlay-ports/pdfjs` (download `pdfjs-5.6.205-dist.zip`, apply
`0001-ladybird-embed.patch`). The native DeBeOS/Haiku recipe does not use
vcpkg, so the assets were never bundled: `resource://ladybird/pdfjs` was absent
and the `MUST()` aborted.

**Before** (asset absent) — every PDF navigation crashed WebContent:

```
UNEXPECTED ERROR: stat: No such file or directory
  at /boot/home/lb/Libraries/LibWeb/DOM/DocumentLoading.cpp:447
CRASH: Received signal SIGILL (4)
Ladybird(...): WebContent process crashed! Last page loaded: http://127.0.0.1:8099/handoff-test.pdf
```

**Fix** — `recipe/scripts/install-pdfjs.sh` mirrors the vcpkg port (same
version, SHA-512, embed patch) and installs the viewer into
`share/Lagom/ladybird/pdfjs/`; wired as the `pdfjs` phase in
`recipe/scripts/run-wall-build.sh`, run after `build` so the packaged hpkg ships
it.

**After** — a PDF served over `http://127.0.0.1` renders inline in the pdf.js
viewer (toolbar, page `1 of 1`, zoom controls, page content). No WebContent
crash; the WebContent log shows the pdf.js viewer running (`Window.print`
interface calls from its toolbar init).

![pdf.js inline render](pdf-inline-render.png)

## Not supported upstream at 90998c5d — reported, not faked

Verified against the upstream source (and the `UI/Qt/` reference). The chrome
cannot wire what the engine does not expose.

| Item | Evidence | Status |
|------|----------|--------|
| Autofill / passwords | `Libraries/LibWeb/CredentialManagement/CredentialsContainer.cpp:34,41,48,55` — `get`/`store`/`create`/`prevent_silent_access` are all `dbgln("FIXME: Unimplemented ...")`. No autofill/credential-save callback exists in the chrome hook surface (`Libraries/LibWebView/ViewImplementation.h`). `LibWebView/Autocomplete.*` is URL-bar/omnibox suggestion only, not form fill. `UI/Qt/` has no password manager. | No engine support |
| Reader mode | No reader/readability feature in `Libraries`/`UI`/`Services`; only `ReadableStreamReaderMode` (Streams spec) and clang-tidy `readability-*` comments. `UI/Qt/` has no reader action. | No engine support |
| Translate | No translation engine/API; only `painter.translate`/CSS transforms and `UI/Qt/CMakeLists.txt:145 NO_TRANSLATIONS`. `UI/Haiku/CMakeLists.txt` notes `libtranslation is not used`. | No engine support |
| Extensions (WebExtensions) | No WebExtensions runtime, `manifest.json`, `chrome.runtime` or CRX handling. Only a DevTools RDP stub `Libraries/LibDevTools/Actors/RootActor.cpp:124` returning `addons` = `JsonArray {}`. | No engine support |
| Sync | No account/sync service anywhere in `Libraries`/`UI`/`Services`; only an Android OS `cloud-backup` rule (`UI/Android/.../data_extraction_rules.xml`). | No engine support |

These five are larger engine efforts (the issue itself files them under "parity,
not correctness"); each is left for the owner to schedule rather than stubbed in
the chrome.

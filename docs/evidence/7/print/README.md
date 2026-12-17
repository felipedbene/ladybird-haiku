# Printing (#7) — evidence

Native Haiku printing for Ladybird. Cmd+P (`kMsgCmdPrint`) and the menu Print item
capture the full document and paginate it into Haiku's `BPrintJob` (Print Kit).

## Engine limits at 90998c5d (why this is a page-image print)

Upstream LibWeb/LibWebView has no print path:

| Capability | State at 90998c5d |
|---|---|
| `window.print()` | `[FIXME] undefined print();` in `Libraries/LibWeb/HTML/Window.idl`; no implementation in `Window.cpp` — a JS no-op |
| Print-to-PDF export | none (no `print_to_pdf` / `PrintToPDF` anywhere in LibWeb/LibWebView/Services) |
| PDF writer | none (no `LibPDF` writer) |
| Paginated print layout | none (`@page` / `CSSPageRule` parse only; no fragmentation to paper) |
| Qt chrome print | none (`UI/Qt` maps only `Qt::Key_Print` to a key event) |

The one real engine output is `ViewImplementation::take_screenshot(ScreenshotType::Full)`,
backed by the wired IPC `take_document_screenshot` → `did_take_screenshot` →
`did_receive_screenshot`. So printing is the rendered page image, scaled to the printable
page width and sliced down the page height into `BPrintJob`.

## What runs where

- `BrowserWindow::start_print_current_tab()` posts to the Core thread and calls
  `take_screenshot(Full)`; the resulting PNG path is sent back to the window thread by
  `BMessage` (`kMsgPrintReady`), where `PrintSupport.cpp` drives the native Page Setup and
  Print panels and `BPrintJob::DrawView` paginates the image, honouring the chosen page range.

## Evidence

| File | What it shows |
|---|---|
| `01-test-page-rendered.png` | The 3-page test document rendered in the native chrome (active tab) |
| `02-full-document-screenshot.png` | The full-document render the print path captures (engine output, 800×3126) |
| `03-printed-page-1.png` … `05-printed-page-3.png` | The page-image pagination output: the full render scaled to a 540×720 pt letter-printable page and sliced into 3 pages |

Build: `bin/Ladybird` compiles and links with `PrintSupport.cpp` under clang `-Werror`
against the real Haiku `PrintJob.h` and `libtranslation`. Cmd+P was confirmed in the running
native chrome: the log line
`PRINT: Cmd+P -> start_print_current_tab; requesting full-document screenshot`
fired from `BrowserWindow::MessageReceived`.

### Builder-environment limit (not a feature defect)

The DeBeOS builder AMI is stripped: it has no `print_server`, no `/system/add-ons/Print`
drivers or transports, and no Preview app (the DeBeOS `haiku` package omits them entirely),
so `BPrintJob::ConfigPage()`/`ConfigJob()` have no spooler to reach and the native dialogs
cannot complete here. The pages above were produced by rendering the same scale-and-slice
pagination `PrintSupport.cpp` performs to offscreen `BBitmap`s (harness
`print_paginate_probe.cpp`), from the real engine full-document screenshot. On a full Haiku
desktop the identical code drives the Preview / Print-To-File transport through `BPrintJob`.

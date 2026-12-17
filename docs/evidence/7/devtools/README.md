# Issue #7 P1 — DevTools / view-source / console (track: devtools)

Native Haiku chrome support for the three Inspect/developer commands wired into
`UI/Haiku/Messages.h`: `kMsgCmdViewSource` (Command+U), `kMsgCmdToggleDevTools`
(Command+Option+I), `kMsgCmdShowConsole` (Command+Option+J).

All evidence produced on a `c9g.8xlarge` Graviton builder running DeBeOS/Haiku,
Ladybird built at upstream `90998c5d` with the Haiku UI patch stack. The chrome
was driven over the app_server remote-desktop protocol (loopback `127.0.0.1:10900`).

## What was implemented

| Command | Wiring | Engine API used |
|---|---|---|
| View Source (Command+U) | `BrowserWindow` posts to the current `Tab::view_source()` | `ViewImplementation::get_source()`; WebContent highlights the source and the engine opens it in a new tab (`WebContentPage::did_get_highlighted_source` → `Application::open_blank_new_tab()->load_html()`) |
| Toggle DevTools (Command+Option+I) | `BrowserWindow` → Core → `WebView::Application::toggle_devtools_enabled()`; the `Application::on_devtools_enabled/disabled` overrides report the new state and loopback address to the active window as a dialog | `WebView::Application::toggle_devtools_enabled()`, `browser_options().devtools_port` |
| Console (Command+Option+J) | New `ConsoleWindow` (its own looper); `Tab` forwards `on_console_message` output and `on_received_js_console_result` to it; the prompt runs `Tab::js_console_input()` | `ViewImplementation::on_console_message` (`WebView::ConsoleOutput`), `js_console_input()`, `on_received_js_console_result` |

## builder-security

The upstream DevTools TCP server binds `0.0.0.0` (all interfaces,
`LibDevTools/DevToolsServer.cpp`). This track changes that bind to the IPv4
loopback so the Firefox DevTools endpoint is reachable only on the box, never
from another machine. This required exposure fix is carried in the same change
(`ladybird-haiku-ui.patch` and `p1-src/devtools.patch`).

## Evidence

1. **viewsource-newtab.png** — Command+U on the test page opens a new tab
   (`about:srcdoc`) showing the page's syntax-highlighted HTML source with line
   numbers (the engine's `highlight_source` output).
2. **console-levels.png** — the console window showing one message at each level
   from script run at the prompt: `[log]` (default), `[info]` (blue), `[warn]`
   (orange), `[error]` (red), the echoed input line, and the evaluated result
   (`< {"type":"undefined"}`).
3. **console-eval.png** — the console evaluating `console.error("boom from prompt");2+3*4`:
   the `[error]` message (red) plus the result `< 14` (green).
4. **devtools-dialog.png** — the DevTools status dialog raised by the
   `on_devtools_enabled` hook: *"DevTools server listening on 127.0.0.1:6000 …
   The server binds to loopback only and is not reachable from other machines."*
5. **devtools-netstat.txt** — the live listen table while the DevTools server
   runs. The Ladybird DevTools socket is `localhost.localdomain:6000` (loopback
   only); contrast `remote_broker` on `*:10902` (all interfaces). Proves the
   loopback bind at the socket level.
6. **console-test-page.png** — the test page used (`console-test.html`).

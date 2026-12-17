<!-- Copyright (c) 2026 Amazon.com and Affiliates. -->
<!-- SPDX-License-Identifier: CC-BY-4.0 -->

# Issue #7 (P2) — status bubble, tooltips, rich clipboard, theme color, external schemes

Native-UI evidence captured on a Graviton Haiku (DeBeOS) builder from
`felipedbee/ladybird-haiku@p1/statusbar`, built on the pinned Ladybird
`90998c5d` plus the Haiku port patch stack. Ladybird ran on the box's remote
`app_server` desktop; frames were captured with the project's `rdcapture.py`.

| File | Shows |
|---|---|
| `theme-color.png` | A page with `<meta name=theme-color content="#8e44ad">` tinting the tab strip purple, with readable (white) tab text. |
| `link-hover-bubble.png` | Hovering a link paints a bottom-left overlay bubble with the full target URL (`on_link_hover` / `on_link_unhover`). |
| `title-tooltip.png` | Hovering an element with a `title=` attribute shows a native Haiku `BToolTip` (`on_enter_tooltip_area` / `on_leave_tooltip_area`). |
| `clipboard-image.txt` | Copy Image puts both `image/png` and an archived `image/bitmap` BBitmap on the system clipboard (Translation Kit path), so native Haiku apps can paste a copied image. |
| `external-scheme-dialog.png` | Clicking a `mailto:` link routes through `on_request_external_url_confirmation` and `Application::resolve_external_url_handler`, which queries `be_roster` for the `application/x-vnd.Be.URL.mailto` handler; on a box with no mail app registered the native "no application registered" dialog is shown (the confirm-and-launch path runs identically once a handler resolves). |

Notes:
- The browser window was temporarily sized to fit the 1200x760 test desktop so
  the bottom-of-page status bubble is on screen; the shipped default window size
  is unchanged.
- `prefers-color-scheme` already follows the Haiku UI palette through
  `WebViewBridge::make_system_theme()` (the `IsDark` flag, resolved in the
  engine's default `Auto` mode); this change does not alter that path.

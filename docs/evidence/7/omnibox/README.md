<!-- Copyright (c) 2026 Amazon.com and Affiliates. -->
<!-- SPDX-License-Identifier: CC-BY-4.0 -->

# Evidence: Omnibox suggestions, security indicator, load progress (#7 P2)

Built on a native Graviton (c9g.8xlarge) Haiku builder from branch `p1/omnibox`
(`ninja ladybird WebContent WebDriver headless-shot`, exit 0). Ladybird was launched
onto the box's remote app_server desktop (`TARGET_SCREEN=10900`) and driven through the
remote-desktop protocol; frames were captured from that session.

A search engine (DuckDuckGo, suggestions enabled) was selected in the profile settings
before capture, because typed-text search and remote autocomplete both require a
configured engine; no engine is configured by default.

## Files

| File | What it shows |
|---|---|
| 01-omnibox-suggestions-dropdown.png | Typing `wikipedia` opens the suggestion dropdown: a verbatim "Search with DuckDuckGo" row plus the engine's autocomplete results. |
| 02-search-landed-duckduckgo.png | Pressing Enter on the non-URL text `wikipedia` loaded `https://duckduckgo.com/?q=wikipedia&ia=web`. |
| 03-security-https.png / -zoom | HTTPS page: a closed green padlock at the left of the location field. |
| 04-security-http-zoom.png | HTTP page (`http://127.0.0.1:8080/`): an open amber padlock. |
| 05-security-file-zoom.png | `file://` page: a document glyph. |
| 06-site-info-panel.png | Clicking the indicator opens the site-info panel: address, connection security, permission state. |
| 07-load-progress-midload.png | A slow `127.0.0.1` server mid-load: the indeterminate progress line animates under the toolbar; the toolbar button reads "Stop". |

## Behaviour notes

- Suggestions come from `WebView::Autocomplete`, which fuses local history/bookmark
  matches with the configured engine's remote autocomplete. Local matches depend on a
  populated history/bookmark store; the remote and verbatim suggestions are shown above.
- Arrow keys move the dropdown highlight; Enter opens the highlighted row (or the typed
  text when none is highlighted); Escape closes the dropdown, then restores the URL.
- The security indicator reflects the URL scheme (https / http / file / about:). LibWebView
  does not surface the server certificate to the chrome at revision 90998c5d, so the panel
  reports connection security by scheme and does not show certificate details.
- LibWebView reports loading as a boolean with no byte-level progress, so the progress line
  is an indeterminate animation shown while a page loads and cleared when loading ends.
- The indicator is drawn with filled/stroked rectangles and straight lines (no arc/ellipse
  primitives) so it renders identically on the real display and in the remote-desktop capture.

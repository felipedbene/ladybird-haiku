# Evidence — issue #6 findings 2 and 5 (new-tab start page, title-bar colour)

Native Haiku chrome built from branch `p1/newtab` on a c9g.8xlarge Graviton
builder (Ladybird engine at upstream `90998c5d`). Captured on the builder's
remote `app_server` desktop (`TARGET_SCREEN=10900`) at 1200x760.

## Finding 2 — new tab was a blank page

Upstream `Base/res/ladybird/about-pages/newtab.html` is intentionally empty (a
`<title>` and favicon only), so `about:newtab` rendered as a blank white page.
The Haiku build now stages a start page over that resource: a centered
search/address field and a row of quick-link tiles. The engine is not patched;
the override is a CMake staging step in `UI/Haiku/CMakeLists.txt`, and a
user-set new-tab URL still bypasses `about:newtab`.

| File | What it shows |
|------|----------------|
| `00-first-run-before.png` | First-run window; the active tab's content area is the blank upstream new-tab page. |
| `01-start-page.png` | `about:newtab` with the new start page: `Ladybird` wordmark, focused search/address field, hint line, and six quick-link tiles (Haiku, Ladybird, GitHub, Wikipedia, DuckDuckGo, Hacker News). The omnibox still reads the clean `about:newtab`. |
| `02-search-navigates.png` | After clicking the search field, typing `haiku project`, and pressing Enter: the tab navigated to `https://duckduckgo.com/?q=haiku+project&ia=web` and rendered live results. Input that looks like a URL is opened directly; otherwise it is searched. |

Driven with `rdcapture.py` (`clicktype` workload: click the field, type, Enter).

## Finding 5 — title-bar colour reads as unfinished

The bright yellow/gold band is **Haiku's own native window-tab decorator** for
the active window (`B_DOCUMENT_WINDOW_LOOK`), not anything Ladybird draws. The
dark-blue area in the original review frame is the Haiku desktop background
behind the window tab, not part of a Ladybird title bar.

| File | What it shows |
|------|----------------|
| `03-titlebar-native-decorator.png` | A stock Tracker window (folder `evi`) is active and carries the identical yellow tab; the Ladybird window behind it is inactive and carries the standard grey tab. The decorator is the OS's, and its colour is the active-window indicator. |

Conclusion: keep the native decorator (do not hide it). The accent already
carries a role — it marks the focused window and shows its title, which tracks
the active page (`New Tab - Ladybird`, then `haiku project at DuckDuckGo -
Ladybird`). Ladybird's own chrome below the decorator already uses the system
panel background (`B_PANEL_BACKGROUND_COLOR`), so the window reads as one
coherent Haiku surface. No code change is warranted for finding 5; it is
expected Haiku behaviour, documented here.

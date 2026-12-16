# Issue #6 finding #1 — tab-label verification (PR #8)

Native-UI capture on a c9g.8xlarge Graviton builder (DeBeOS Haiku, canonical AMI
`ami-08d98825dd913c94c`), full `run-wall-build.sh all` build at branch
`fix/6-tab-title-garble` (head `2ba6982`). Screens captured from app_server's
remote-desktop backend (`127.0.0.1:10900`) with `rdcapture.py`.

| File | Scenario | Tab label shown | Code path in `Tab::display_title()` |
|---|---|---|---|
| `pr8-01-about-welcome-tab.png` | Default landing page `about:welcome` | `Welcome` | `about:` branch → named by chrome |
| `pr8-02-real-title-tab.png` | Local page with `<title>Ladybird PR8 Title Test</title>` | `Ladybird PR8 Title Test` | cleaned document title |
| `pr8-03-empty-title-url-fallback.png` | Local page with whitespace-only `<title>` | `file:///boot/home/pr8/empty.html` | empty cleaned title → URL fallback |
| `pr8-04-about-newtab-tab.png` | `about:newtab` (served as `about:srcdoc`, the page that produced the original garble) | `New Tab` | `about:` branch → named by chrome |

In every capture no raw engine title (`about:srcdocThat binary at /Us...`) reaches
the tab strip. In `pr8-02`, `pr8-03` and `pr8-04` the active (highlighted) tab is
the one whose page is displayed, confirming finding #3 (active-tab highlight
matches content).

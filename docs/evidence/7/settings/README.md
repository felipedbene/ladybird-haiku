# Evidence — Settings / preferences page (#7 P1)

Native chrome entry point to the upstream `about:settings` WebUI (backed by
`WebView::Settings`). Built on a c9g.8xlarge Haiku Graviton builder from branch
`p1/settings`; `ninja ladybird WebContent WebDriver headless-shot` green. Driven on
the box's remote `app_server` desktop (`TARGET_SCREEN=10900`) and captured with
`rdcapture.py`. Local-only listener (`127.0.0.1:8137`) served a distinctive new-tab
page and a `/search?q=` echo endpoint so behavioral assertions are deterministic and
offline.

## What the change does
`BrowserWindow::MessageReceived` now handles `kMsgCmdShowSettings` (Command+,): it
reuses an open `about:settings` tab via `WindowModel::activate_tab_with_url(URL::about_settings())`,
otherwise opens it in a new foreground tab. This mirrors upstream
`Application::open_settings_page_action` (`UI/Qt`) and `ViewDownloads`/`ViewHistory`.

## How settings take effect in the Haiku chrome
No redundant chrome-side observer was added, because the relevant settings already
propagate in this tree:

| Setting | Mechanism (already present) |
|---|---|
| New tab page URL | `settings().new_tab_page_url()` read live on every new tab / startup tab (`BrowserWindow.cpp` kMsgNewTab, `Application.cpp`) |
| Search engine | `sanitize_url` with the configured engine at navigation time (`ViewImplementation`, `Tab.cpp`) |
| Autocomplete / suggestions | `LibWebView/Autocomplete` is itself a `SettingsObserver` |
| Languages, DNT/GPC, content settings, browsing behavior, DNS, autoplay | `LibWebView/ViewImplementation` is a `SettingsObserver` and pushes each to its WebContent process per view |

The chrome change under test is the Command+, entry point and settings-tab reuse.

## Screenshots
1. `01-cmd-comma-opens-settings.png` — Command+, opens `about:settings`; the WebUI
   renders (General/Search/Permissions/… tabs). Tab strip: one `Welcome`, one
   `about:settings`. A second Command+, reused the same tab (no duplicate).
2. `02-settings-page-reflects-persisted-newtab-url.png` — after relaunch with
   `Settings.json` seeded as the WebUI would persist it, the **New Tab Page URL** field
   shows `http://127.0.0.1:8137/newtab.html`. Proves persistence and that the page reads
   the live settings store. Still exactly one `about:settings` tab.
3. `03-omnibox-search-routed-via-configured-engine.png` — typing the plain words
   `haiku browser parity test` in the omnibox navigated to
   `http://127.0.0.1:8137/search?q=haiku%20browser%20parity%20test` (the configured
   `LocalTest` engine). Server log confirmed the `GET /search?q=…`.
4. `04-cmd-t-opens-configured-new-tab-page.png` — Command+T opened the configured new
   tab page (`CUSTOM NEW TAB PAGE`). Tab strip shows one `about:settings` tab throughout.
5. `05-persisted-new-tab-page-after-relaunch.png` — the first tab after a cold relaunch
   is the configured new tab page, loaded from the persisted setting.

## Note on how settings were set for the behavioral runs
Search engine and new-tab-page URL were seeded into the profile's `Settings.json` — the
exact on-disk JSON the `about:settings` WebUI persists (`newTabPageURL`,
`searchEngine.engine` + `searchEngine.custom`) — so the search-routing and new-tab
assertions are deterministic and need no live network. Screenshot 2 shows the WebUI
rendering those persisted values; driving the WebUI form controls blind over the remote
desktop was avoided deliberately in favor of the on-disk equivalent the page writes.

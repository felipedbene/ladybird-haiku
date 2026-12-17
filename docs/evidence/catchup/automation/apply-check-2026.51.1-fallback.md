## Upstream apply-check — `2026.51.1`

- Upstream commit: `e73588885f7352287e4211c1596f8a8283cd9472`
- Port ref: `catchup/2026.51.1` @ `091f3e7`
- Patch order from: fallback list (run-wall-build.sh not parseable)

### `recipe/patches/ladybird-haiku.patch`

| File | git apply --check |
|---|---|
| `CMakeLists.txt` | ❌ error: patch failed: CMakeLists.txt:139 |
| `Libraries/LibCompositing/CMakeLists.txt` | ❌ error: patch failed: Libraries/LibCompositing/CMakeLists.txt:56 |
| `Libraries/LibCore/Environment.cpp` | ✅ |
| `Libraries/LibCore/LocalServer.cpp` | ✅ |
| `Libraries/LibJS/CMakeLists.txt` | ❌ error: patch failed: Libraries/LibJS/CMakeLists.txt:334 |
| `Libraries/LibWasm/AbstractMachine/BytecodeInterpreter.cpp` | ❌ error: Libraries/LibWasm/AbstractMachine/BytecodeInterpreter.cpp: No such file or directory |
| `Libraries/LibWasm/CMakeLists.txt` | ❌ error: patch failed: Libraries/LibWasm/CMakeLists.txt:22 |
| `Meta/CMake/check_for_dependencies.cmake` | ❌ error: patch failed: Meta/CMake/check_for_dependencies.cmake:91 |
| `Meta/CMake/cmake_options.cmake` | ❌ error: patch failed: Meta/CMake/cmake_options.cmake:22 |
| `Meta/CMake/compile_options.cmake` | ✅ |
| `Meta/CMake/rust_crate.cmake` | ❌ error: patch failed: Meta/CMake/rust_crate.cmake:293 |
| `Meta/CMake/sync_rust_ffi_header.cmake` | ❌ error: patch failed: Meta/CMake/sync_rust_ffi_header.cmake:13 |
| `AK/ThreadID.cpp` | ✅ |

**Result: ❌ does not apply.** Later patches are checked against the tree without it.

### `ladybird-services-haiku.patch` — missing, skipped

Patch file not present in the port; not part of this stack yet.

### `ladybird-wasm-haiku.patch` — missing, skipped

Patch file not present in the port; not part of this stack yet.

### `ladybird-audio-haiku.patch`

| File | git apply --check |
|---|---|
| `Libraries/LibMedia/Audio/PlaybackStreamHaiku.cpp` | ✅ |
| `Libraries/LibMedia/Audio/PlaybackStreamHaiku.h` | ✅ |
| `Libraries/LibMedia/CMakeLists.txt` | ❌ error: patch failed: Libraries/LibMedia/CMakeLists.txt:160 |
| `Meta/CMake/audio.cmake` | ✅ |

**Result: ❌ does not apply.** Later patches are checked against the tree without it.

### `ladybird-haiku-ui.patch`

| File | git apply --check |
|---|---|
| `CMakeLists.txt` | ❌ error: patch failed: CMakeLists.txt:132 |
| `Libraries/LibCore/LocalServer.cpp` | ❌ error: patch failed: Libraries/LibCore/LocalServer.cpp:73 |
| `Libraries/LibWebView/Process.cpp` | ❌ error: patch failed: Libraries/LibWebView/Process.cpp:341 |
| `Meta/CMake/cmake_options.cmake` | ❌ error: patch failed: Meta/CMake/cmake_options.cmake:22 |
| `UI/CMakeLists.txt` | ❌ error: patch failed: UI/CMakeLists.txt:49 |
| `UI/Haiku/Application.cpp` | ✅ |
| `UI/Haiku/Application.h` | ✅ |
| `UI/Haiku/BrowserWindow.cpp` | ✅ |
| `UI/Haiku/BrowserWindow.h` | ✅ |
| `UI/Haiku/CMakeLists.txt` | ✅ |
| `UI/Haiku/Dialogs.cpp` | ✅ |
| `UI/Haiku/Dialogs.h` | ✅ |
| `UI/Haiku/KeyMapping.cpp` | ✅ |
| `UI/Haiku/KeyMapping.h` | ✅ |
| `UI/Haiku/Ladybird.rdef` | ✅ |
| `UI/Haiku/Messages.h` | ✅ |
| `UI/Haiku/PageView.cpp` | ✅ |
| `UI/Haiku/PageView.h` | ✅ |
| `UI/Haiku/PresentSurface.h` | ✅ |
| `UI/Haiku/Tab.cpp` | ✅ |
| `UI/Haiku/Tab.h` | ✅ |
| `UI/Haiku/TabStrip.cpp` | ✅ |
| `UI/Haiku/TabStrip.h` | ✅ |
| `UI/Haiku/WebViewBridge.cpp` | ✅ |
| `UI/Haiku/WebViewBridge.h` | ✅ |
| `UI/Haiku/WindowModel.cpp` | ✅ |
| `UI/Haiku/WindowModel.h` | ✅ |
| `UI/Haiku/main.cpp` | ✅ |
| `UI/Haiku/CrashOverlay.cpp` | ✅ |
| `UI/Haiku/CrashOverlay.h` | ✅ |
| `UI/Haiku/GeolocationProviderHaiku.cpp` | ✅ |
| `UI/Haiku/GeolocationProviderHaiku.h` | ✅ |
| `Libraries/LibDevTools/DevToolsServer.cpp` | ❌ error: patch failed: Libraries/LibDevTools/DevToolsServer.cpp:25 |
| `UI/Haiku/Bookmarks.cpp` | ✅ |
| `UI/Haiku/Bookmarks.h` | ✅ |
| `UI/Haiku/BookmarksBar.cpp` | ✅ |
| `UI/Haiku/BookmarksBar.h` | ✅ |
| `UI/Haiku/BookmarksWindow.cpp` | ✅ |
| `UI/Haiku/BookmarksWindow.h` | ✅ |
| `UI/Haiku/ConsoleWindow.cpp` | ✅ |
| `UI/Haiku/ConsoleWindow.h` | ✅ |
| `UI/Haiku/DevToolsMessages.h` | ✅ |
| `UI/Haiku/DownloadManager.cpp` | ✅ |
| `UI/Haiku/DownloadManager.h` | ✅ |
| `UI/Haiku/DownloadsWindow.cpp` | ✅ |
| `UI/Haiku/DownloadsWindow.h` | ✅ |
| `UI/Haiku/FindBar.cpp` | ✅ |
| `UI/Haiku/FindBar.h` | ✅ |
| `UI/Haiku/LoadProgressView.cpp` | ✅ |
| `UI/Haiku/LoadProgressView.h` | ✅ |
| `UI/Haiku/PrintSupport.cpp` | ✅ |
| `UI/Haiku/PrintSupport.h` | ✅ |
| `UI/Haiku/ProfilePrompt.cpp` | ✅ |
| `UI/Haiku/ProfilePrompt.h` | ✅ |
| `UI/Haiku/SecurityButton.cpp` | ✅ |
| `UI/Haiku/SecurityButton.h` | ✅ |
| `UI/Haiku/SuggestionWindow.cpp` | ✅ |
| `UI/Haiku/SuggestionWindow.h` | ✅ |
| `UI/Haiku/resources/newtab.html` | ✅ |

**Result: ❌ does not apply.** Later patches are checked against the tree without it.

---
**Overall: ❌ FAIL** — patches needing a rebase onto `2026.51.1`: recipe/patches/ladybird-haiku.patch, ladybird-audio-haiku.patch, ladybird-haiku-ui.patch

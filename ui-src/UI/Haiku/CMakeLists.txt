# Native Haiku (DeBeOS) chrome for Ladybird.
#
# Threading model, which every file here follows (see Application.h):
#   - the team main thread runs Core::EventLoop and owns every LibWebView/LibIPC
#     object (the stock EventLoopManagerUnix path headless-shot already uses);
#   - the BApplication is constructed and Run() on its own spawned thread;
#   - each BWindow is its own looper thread and only touches BViews.
add_executable(ladybird main.cpp)
target_sources(ladybird PRIVATE
    Application.cpp
    BookmarkStore.cpp
    Bookmarks.cpp
    BookmarksBar.cpp
    BookmarksWindow.cpp
    BrowserWindow.cpp
    ConsoleWindow.cpp
    CrashOverlay.cpp
    DownloadManager.cpp
    DownloadsWindow.cpp
    HubConnection.cpp
    LoadProgressView.cpp
    SecurityButton.cpp
    SessionHistorySnapshotStorage.cpp
    SessionStore.cpp
    SuggestionWindow.cpp
    Dialogs.cpp
    FindBar.cpp
    GeolocationProviderHaiku.cpp
    KeyMapping.cpp
    PageView.cpp
    PrintSupport.cpp
    ProfilePrompt.cpp
    Tab.cpp
    TabStrip.cpp
    WebViewBridge.cpp
    WindowModel.cpp
)
# NOTE (chrome integrator): the chrome-menus and chrome-window sub-groups may add further UI/Haiku sources at the
# tag (e.g. ContextMenus.cpp for the ContextMenuRequest-based menus, or permission/notification stubs). When their
# branches merge, add every new .cpp they introduce to the SOURCES list above -- see ui-src/requests/*.md.

# libbe: BApplication/BWindow/BView/BBitmap/BTextControl/BAlert/BClipboard/BPrintJob.
# libtracker: BFilePanel, the native <input type=file> picker (issue #9).
# libtranslation: BTranslationUtils, used to load a screenshot PNG to print and to store an archived BBitmap on
# the clipboard for "Copy Image" (issue #7).
# Every NEEDED entry becomes a package requirement, so nothing is linked speculatively.
# LibDatabase (SQLite-backed) is required by the re-homed SessionStore / SessionHistorySnapshotStorage: upstream
# 2026.51.1 rewrote SessionStore as a LibDatabase-backed event store. The in-memory SessionStore::create() variant
# the Application uses for now does NOT remove this build/link dependency -- the full Database-backed implementation
# still compiles in those files. LibDatabase itself pulls in SQLite3, so cross-group request C1 (LibDatabase +
# SQLite build and link on Haiku arm64) is a HARD dependency for this UI patch, not just a session-restore feature
# gate. LibUnicode matches UI/Qt's link set for these stores.
target_link_libraries(ladybird PRIVATE be tracker translation LibFileSystem LibDatabase LibUnicode)

# OUTPUT_NAME "Ladybird" (WebDriver launches a binary of that name,
# Services/WebDriver/main.cpp) and share/Lagom resources in the build tree.
create_ladybird_bundle(ladybird)

# Application identity: signature, launch flags, version, supported types and
# the vector icon. rc and xres ship in the base image; mimeset is deliberately
# not used, because it is a silent no-op without an app_server and BAppFileInfo
# falls back from attributes to resources anyway.
find_program(HAIKU_RC_EXECUTABLE rc REQUIRED)
find_program(HAIKU_XRES_EXECUTABLE xres REQUIRED)
set(ladybird_haiku_rsrc "${CMAKE_CURRENT_BINARY_DIR}/Ladybird.rsrc")
add_custom_command(
    OUTPUT "${ladybird_haiku_rsrc}"
    COMMAND "${HAIKU_RC_EXECUTABLE}" -o "${ladybird_haiku_rsrc}" "${CMAKE_CURRENT_SOURCE_DIR}/Ladybird.rdef"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Ladybird.rdef"
    VERBATIM
)
add_custom_target(ladybird_haiku_resources DEPENDS "${ladybird_haiku_rsrc}")
add_dependencies(ladybird ladybird_haiku_resources)
add_custom_command(TARGET ladybird POST_BUILD
    COMMAND "${HAIKU_XRES_EXECUTABLE}" -o "$<TARGET_FILE:ladybird>" "${ladybird_haiku_rsrc}"
    VERBATIM
)

# DeBeOS/Haiku: give about:newtab a usable start page.
#
# Upstream's Base/res/ladybird/about-pages/newtab.html is intentionally empty
# (a title and favicon only), so a new tab renders as a blank page (#6,
# finding 2). This stages a Haiku-provided start page -- a centered search /
# address prompt and quick-link tiles -- over the bundled copy, after
# create_ladybird_bundle()'s own resource copy has run (the command depends on
# ladybird_build_resource_files). The engine's own resource file is left
# untouched, and a user-set new-tab URL still bypasses about:newtab entirely.
set(ladybird_haiku_newtab_src "${CMAKE_CURRENT_SOURCE_DIR}/resources/newtab.html")
set(ladybird_haiku_newtab_dst "${CMAKE_BINARY_DIR}/${IN_BUILD_PREFIX}${CMAKE_INSTALL_DATADIR}/Lagom/ladybird/about-pages/newtab.html")
set(ladybird_haiku_newtab_stamp "${CMAKE_CURRENT_BINARY_DIR}/newtab-page.stamp")
add_custom_command(
    OUTPUT "${ladybird_haiku_newtab_stamp}"
    DEPENDS "${ladybird_haiku_newtab_src}" ladybird_build_resource_files
    COMMAND "${CMAKE_COMMAND}" -E copy "${ladybird_haiku_newtab_src}" "${ladybird_haiku_newtab_dst}"
    COMMAND "${CMAKE_COMMAND}" -E touch "${ladybird_haiku_newtab_stamp}"
    COMMENT "Staging DeBeOS start page over about:newtab"
    VERBATIM
)
add_custom_target(ladybird_haiku_newtab_page DEPENDS "${ladybird_haiku_newtab_stamp}")
add_dependencies(ladybird ladybird_haiku_newtab_page)

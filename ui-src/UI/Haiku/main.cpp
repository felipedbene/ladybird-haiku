/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Native Haiku (DeBeOS) front end for Ladybird. Structure mirrors UI/Qt/main.cpp; the threading model is
 * described in Application.h.
 */

#include <AK/LexicalPath.h>
#include <LibCore/Process.h>
#include <LibCore/System.h>
#include <LibFileSystem/FileSystem.h>
#include <LibMain/Main.h>
#include <LibWebView/BrowserProcess.h>
#include <LibWebView/CrashReportStore.h>
#include <LibWebView/URL.h>
#include <UI/Haiku/Application.h>
#include <UI/Haiku/Tab.h>
#include <UI/Haiku/WebViewBridge.h>
#include <UI/Haiku/GeolocationProviderHaiku.h>
#include <UI/Haiku/WindowModel.h>

#include <sys/wait.h>
#include <unistd.h>

// platform_init() treats its argument as the application directory (Utilities.cpp:54-55). Resolve symlinks so a
// launch through a symlink still yields apps/Ladybird/bin; find_prefix() then gives apps/Ladybird, hence
// share/Lagom and the helpers in bin/ (Utilities.cpp:62-71, 89, 96-110). image_info.name is the path as executed,
// not realpath'd (LibCore/System.cpp:884-893), so this is not left to chance.
static ErrorOr<ByteString> resolved_application_directory()
{
    auto executable = TRY(Core::System::current_executable_path());
    auto real = TRY(FileSystem::real_path(executable));
    return LexicalPath::dirname(real);
}

// Helpers exit when their IPC socket to us closes; nothing else ends them on Haiku (see Application::begin_shutdown).
// A helper that ignores EOF (WebContent spinning in script, for instance) would outlive us, so wait with a bound,
// then escalate. Every escalation is logged: the hardware proof greps for these lines.
static void reap_helpers(Vector<pid_t> const& pids)
{
    if (pids.is_empty())
        return;
    auto wait_all = [&](int budget_ms) {
        for (int waited = 0; waited <= budget_ms; waited += 50) {
            bool all_gone = true;
            for (auto pid : pids) {
                auto result = Core::System::waitpid(pid, WNOHANG);
                // ECHILD: already reaped by ProcessMonitor before it was destroyed, or not our child.
                if (!result.is_error() && result.value().pid == 0 && kill(pid, 0) == 0)
                    all_gone = false;
            }
            if (all_gone)
                return true;
            usleep(50'000);
        }
        return false;
    };
    if (wait_all(3000))
        return;
    for (auto mode : { Core::Process::TerminationMode::Graceful, Core::Process::TerminationMode::Forceful }) {
        for (auto pid : pids) {
            if (kill(pid, 0) != 0)
                continue;
            if (Core::Process::terminate_process(pid, mode).is_error())
                continue;
            warnln("Ladybird: helper {} still alive at shutdown, sent {}", pid, mode == Core::Process::TerminationMode::Graceful ? "SIGTERM"sv : "SIGKILL"sv);
        }
        if (wait_all(1000))
            return;
    }
}

ErrorOr<int> ladybird_main(Main::Arguments arguments)
{
    AK::set_rich_debug_enabled(true);

    // Haiku has no system location service. Register a provider that reports available and gathers consent
    // through a native allow/deny prompt; geolocation is then enabled below so the engine routes requests to it
    // instead of answering every one with an emulated denial.
    Ladybird::install_haiku_geolocation_provider();

    if (auto result = WebView::CrashReportStore::the().initialize_browser_crash_handler(); result.is_error())
        warnln("Could not prepare Browser crash reporting: {}", result.error());

    OwnPtr<Ladybird::Application> app = TRY(Ladybird::Application::create(arguments, TRY(resolved_application_directory())));
    if (app->should_exit_after_profile_coordination()) {
        // Another Ladybird owns this profile; our URLs went over its BrowserProcess socket (BrowserProcess.cpp:65-71).
        // Return before a BApplication exists, so a second Deskbar click leaves no second roster entry.
        outln("Opening in existing process");
        return 0;
    }

    auto const& browser_options = Ladybird::Application::browser_options();

    // The same binary still runs --headless (screenshot, layout dump, ...) without an app_server.
    if (browser_options.headless_mode.has_value())
        return app->execute();

    if (auto result = app->start_haiku_application(); result.is_error()) {
        // initialize() already launched RequestServer, ImageDecoder and friends. Returning with TRY would leave them
        // running with nobody to close their sockets in a timely way, so take them down exactly as a normal exit does.
        auto helper_pids = app->helper_pids();
        app = nullptr;
        reap_helpers(helper_pids);
        return result.release_error();
    }

    auto& browser_process = app->browser_process();
    browser_process.on_open_urls = [&](auto const& urls) {
        for (auto const& url : urls)
            app->open_file(url);
    };
    browser_process.on_new_tab = [&](auto const& urls) {
        auto* window = app->active_window_if_any();
        if (!window) {
            app->new_window(urls);
            return;
        }
        for (size_t i = 0; i < urls.size(); ++i)
            window->new_tab_from_url(urls[i], i == 0 ? Web::HTML::ActivateTab::Yes : Web::HTML::ActivateTab::No);
        window->activate();
    };
    browser_process.on_new_window = [&](auto const& urls) { app->new_window(urls); };

    // Upstream 2026.51.1 moved the bookmark/session/favicon stores out of WebView::Application into the UI; build
    // them now that initialize() has resolved profile().paths() and before the first window opens.
    TRY(app->create_stores());

    // browser_options.urls is never empty: about:newtab by default, about:welcome prepended on first run.
    // Geolocation no longer has a Settings::set_geolocation_enabled toggle; the engine routes to the provider
    // installed above because Application::should_use_os_geolocation() returns false on Haiku.
    app->new_window(browser_options.urls);

    // Earlier crash reports stay in the CrashReportStore. Qt presents them in a widget overlay on the first tab
    // (UI/Qt/main.cpp:145-154, WebContentView::show_earlier_crash_reports); this front end has no review panel yet,
    // so it says so on stderr instead of dropping them silently.
    if (!browser_options.webdriver_browser_endpoint.has_value() && WebView::CrashReportStore::the().has_pending_reports())
        warnln("Ladybird: earlier crash reports are pending; this front end cannot review them yet");

    // Core::EventLoop on this (the team main) thread: the stock path, Application.cpp:2075.
    auto result = app->execute();

    app->stop_haiku_application();
    auto helper_pids = app->helper_pids_at_shutdown();
    // ~Application drops the ProcessManager, closing every helper's transport (LibWebView/Process.cpp:53-58).
    app = nullptr;
    reap_helpers(helper_pids);
    return result;
}

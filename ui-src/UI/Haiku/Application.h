/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

#include <AK/Atomic.h>
#include <AK/Function.h>
#include <AK/HashMap.h>
#include <AK/OwnPtr.h>
#include <AK/NonnullOwnPtr.h>
#include <AK/Vector.h>
#include <LibURL/URL.h>
#include <LibWebView/Application.h>
#include <LibWebView/ExternalURLHandler.h>

#include <OS.h>

namespace Ladybird {

class DownloadManager;
class Tab;
class WindowModel;

inline constexpr char const* application_signature = "application/x-vnd.DeBeOS-Ladybird";

// Threading contract for the whole Haiku front end.
//
// [C] The Core thread is the team's main thread. It runs the stock Core::EventLoop (EventLoopManagerUnix,
//     the path headless-shot proved on Haiku) and owns every LibWebView and LibIPC object. That is not a
//     preference: IPC::ConnectionBase VERIFYs its owner thread (LibIPC/Connection.cpp:79,100,108,152,196) and
//     ProcessManager its creation loop (LibWebView/ProcessManager.cpp:175-179).
// [A] The BApplication is constructed and Run() on its own spawned thread. BLooper::Loop() only requires the
//     constructing thread to be the running one (src/kits/app/Looper.cpp:499-512).
// [W] Each BWindow is its own looper thread and only touches BViews.
//
// [A]/[W] reach [C] only through post_to_core(): EventLoop::deferred_invoke queues under a mutex and wakes the
// loop when called from another thread (LibCore/EventLoopImplementation.cpp:43-48, ThreadEventQueue.cpp:97-104).
// [C] reaches [W] only through BMessenger. [W] and [A] never wait for [C], so no lock-order cycle can form.
class Application final : public WebView::Application {
    WEB_VIEW_APPLICATION(Application)

public:
    virtual ~Application() override;

    // [any] Fire-and-forget. Returns false once the Core loop has stopped accepting work.
    static bool post_to_core(Function<void()>);
    static bool is_core_thread();

    // [C] Spawns the BApplication thread and waits until the BApplication exists, or failed to.
    ErrorOr<void> start_haiku_application();
    // [C] After execute() returned: quits the BApplication and joins its thread.
    void stop_haiku_application();

    // [C] Window bookkeeping.
    WindowModel& new_window(Vector<URL::URL> const& initial_urls, Optional<Web::HTML::PreparedNavigationDescriptor> initial_navigation = {}, WebView::IsPrivate = WebView::IsPrivate::No);

    // [C] Profiles (issue #7): launch a separate Ladybird process bound to a named profile. The engine gives each
    // profile its own config + data directory and routes it to its own process by profile identity
    // (LibWebView/Application.cpp --profile). An empty or whitespace-only name is ignored.
    void launch_profile_window(ByteString profile_name);
    WindowModel* window_model(u64 id);
    WindowModel* active_window_if_any() const;
    void set_active_window(u64 id);
    void window_model_closed(u64 id);
    // [C] The native Downloads window (Cmd+J). Created lazily on first open; dropped when it closes.
    void show_downloads();
    void downloads_window_closed();

    void open_file(URL::URL const&);

    // [C] Explicit quit (Command+Q, Deskbar "Quit", B_QUIT_REQUESTED). Asks first if downloads would be lost.
    void request_quit();
    void quit_confirmed();

    // [C] Helper pids recorded when shutdown began, for main() to reap after ~Application.
    Vector<pid_t> const& helper_pids_at_shutdown() const { return m_helper_pids_at_shutdown; }
    // [C] Every helper the ProcessManager currently knows (everything but the Browser process itself).
    Vector<pid_t> helper_pids();

private:
    explicit Application(ByteString application_directory);

    void begin_shutdown();

    virtual void create_platform_options(WebView::BrowserOptions&, WebView::RequestServerOptions&, WebView::WebContentOptions&) override;

    // Private browsing is real here: each private window's views take the engine's ephemeral session (in-memory
    // cookie/storage/HSTS/favicon jars, history disabled), isolated from the on-disk default session.
    virtual bool supports_private_browsing_windows() const override { return true; }

    virtual Optional<WebView::ViewImplementation&> active_web_view() const override;
    virtual Vector<WebView::ViewImplementation&> active_window_web_views() const override;
    virtual bool activate_tab_with_url(URL::URL const&) const override;

    virtual Optional<WebView::ViewImplementation&> open_blank_new_tab(Web::HTML::ActivateTab) const override;
    virtual void open_url_in_new_tab(URL::URL const&, Web::HTML::ActivateTab) const override;
    virtual void open_urls_in_new_tabs(ReadonlySpan<URL::URL>) const override;
    virtual void open_url_in_new_window(URL::URL const&, WebView::IsPrivate) override;
    virtual void open_navigation_in_new_tab(Web::HTML::PreparedNavigationDescriptor, Web::HTML::ActivateTab) const override;
    virtual void open_navigation_in_new_window(Web::HTML::PreparedNavigationDescriptor, WebView::IsPrivate) override;

    virtual void display_error_dialog(StringView error_message) const override;

    // DevTools server state (issue #7). The base calls these when the Firefox DevTools server actually starts or
    // stops; this front end forwards the new state and its loopback address to the active window for a dialog.
    virtual void on_devtools_enabled() const override;
    virtual void on_devtools_disabled() const override;
    void notify_devtools_state(bool enabled) const;

    virtual bool supports_clipboard_type(ClipboardType) const override;
    virtual Utf16String clipboard_text(ClipboardType) const override;
    virtual void set_clipboard_text(String, ClipboardType) override;
    virtual Web::Clipboard::SystemClipboardItem clipboard_item() const override;
    virtual void insert_clipboard_item(Web::Clipboard::SystemClipboardItem) override;

    // mailto: and other external schemes are opened by Haiku's registered handler application.
    virtual void resolve_external_url_handler(URL::URL const&, WebView::ExternalURLHandlerCallback) const override;

    static status_t be_application_thread_entry(void*);

    thread_id m_be_application_thread { -1 };
    sem_id m_be_application_ready { -1 };
    status_t m_be_application_status { B_NO_INIT };

    OwnPtr<DownloadManager> m_download_manager;
    HashMap<u64, NonnullOwnPtr<WindowModel>> m_windows;
    Vector<u64> m_window_activation_order; // most recently activated last
    u64 m_next_window_id { 1 };
    bool m_quitting { false };
    Vector<pid_t> m_helper_pids_at_shutdown;
};

}

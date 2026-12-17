/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <LibCore/EventLoop.h>
#include <LibCore/Process.h>
#include <LibCore/System.h>
#include <AK/LexicalPath.h>
#include <LibWebView/BrowsingSession.h>
#include <LibWebView/FaviconStore.h>
#include <LibWebView/FileDownloader.h>
#include <LibWebView/Profile.h>
#include <LibWebView/ProcessManager.h>
#include <LibWebView/ExternalURLHandler.h>
#include <UI/Haiku/BookmarkStore.h>
#include <UI/Haiku/SessionStore.h>
#include <UI/Haiku/DownloadManager.h>
#include <LibWebView/Options.h>
#include <UI/Haiku/Application.h>
#include <UI/Haiku/DevToolsMessages.h>
#include <UI/Haiku/Messages.h>
#include <UI/Haiku/Tab.h>
#include <UI/Haiku/WebViewBridge.h>
#include <UI/Haiku/GeolocationProviderHaiku.h>
#include <UI/Haiku/WindowModel.h>

#include <Alert.h>
#include <Application.h>
#include <Bitmap.h>
#include <Clipboard.h>
#include <DataIO.h>
#include <Entry.h>
#include <Path.h>
#include <Roster.h>
#include <TranslationUtils.h>

namespace Ladybird {

static Core::EventLoop* s_core_loop = nullptr;
static thread_id s_core_thread = -1;
static Atomic<bool> s_core_accepting { false };
static Atomic<bool> s_core_has_exited { false };

namespace {

class LadybirdBApplication final : public BApplication {
public:
    explicit LadybirdBApplication(status_t* error)
        // The status_t* constructor reports failure (no app_server, bad signature) instead of calling exit(0)
        // the way the one-argument constructor does (src/kits/app/Application.cpp:533-540).
        : BApplication(application_signature, error)
    {
    }

    // The registrar hands our own argv back (B_ARGV_RECEIVED). Core::ArgsParser already consumed it in
    // WebView::Application::initialize(), and a second launch is routed by BrowserProcess, not by the roster.
    virtual void ArgvReceived(int32, char**) override { }

    // The geolocation permission BAlert (GeolocationProviderHaiku) replies here. The answer is handed to the
    // Core thread, where the provider owns the pending request and invokes the page's success/error callback.
    virtual void MessageReceived(BMessage* message) override
    {
        if (message->what == kMsgGeolocationClosed) {
            auto id = message->GetUInt64("dialog", 0);
            auto allowed = message->GetInt32("which", 0) == 1;
            Application::post_to_core([id, allowed] {
                if (GeolocationProviderHaiku::s_instance != nullptr)
                    GeolocationProviderHaiku::s_instance->resolve(id, allowed);
            });
            return;
        }
        BApplication::MessageReceived(message);
    }

    // Tracker "Open with Ladybird", or a file dropped on the Deskbar entry.
    virtual void RefsReceived(BMessage* message) override
    {
        entry_ref ref;
        for (int32 i = 0; message->FindRef("refs", i, &ref) == B_OK; ++i) {
            BPath path;
            if (BEntry(&ref, true).GetPath(&path) != B_OK)
                continue;
            Application::post_to_core([path = ByteString { path.Path() }] {
                if (auto url = URL::create_with_file_scheme(path); url.has_value())
                    Application::the().open_file(*url);
            });
        }
    }

    // Command+Q in any window and Deskbar's "Quit" both land here. The engine is torn down on the Core thread;
    // the BApplication only goes away once Core has finished, at which point stop_haiku_application() asks again.
    virtual bool QuitRequested() override
    {
        if (s_core_has_exited.load())
            return true;
        Application::post_to_core([] { Application::the().request_quit(); });
        return false;
    }
};

}

Application::Application(ByteString application_directory)
    // platform_init() takes the application *directory* (LibWebCommon/WebView/Utilities.cpp:54-55, 73-94).
    : WebView::Application(move(application_directory))
{
}

Application::~Application()
{
    // Normally empty: the last window closing is what ends the loop. If the loop stopped another way (a signal
    // handler LibWebView installed, for instance), the remaining tabs are destroyed here, on the Core thread and
    // while the ProcessManager the base class owns is still alive, so each page is still closed properly.
    m_windows.clear();
}

bool Application::is_core_thread()
{
    return find_thread(nullptr) == s_core_thread;
}

bool Application::post_to_core(Function<void()> function)
{
    if (!s_core_accepting.load())
        return false;
    // Must be the loop *object*: the free Core::deferred_invoke targets the calling thread's loop (EventLoop.cpp:148-150).
    s_core_loop->deferred_invoke(move(function));
    return true;
}

ErrorOr<void> Application::create_stores()
{
    VERIFY(is_core_thread());
    // WebView::Application::initialize() has already resolved profile().paths() and created settings() (it still
    // does both without a Hub at the tag -- Libraries/LibWebView/Application.cpp create_profile()/m_settings).
    //
    // In-memory FaviconStore and SessionStore for now: the SQL-backed variants need LibDatabase on Haiku arm64
    // (cross-group request C1) and the full persistent session restore is #55. The BookmarkStore still persists
    // to Bookmarks.json on disk, so the #7 bookmarks flows (including relaunch persistence) keep working.
    m_favicon_store = WebView::FaviconStore::create();
    auto bookmarks_path = LexicalPath::join(profile().paths().config, "Bookmarks.json"sv).string();
    m_bookmark_store = make<BookmarkStore>(BookmarkStore::create(bookmarks_path, *m_favicon_store));
    m_session_store = SessionStore::create();
    return {};
}

SessionStore& Application::session_store(WebView::IsPrivate is_private)
{
    auto& self = static_cast<Application&>(the());
    if (is_private == WebView::IsPrivate::No)
        return *self.m_session_store;
    // A private session keeps nothing for the next run and starts empty; create its in-memory store on demand.
    if (!self.m_private_session_store)
        self.m_private_session_store = SessionStore::create();
    return *self.m_private_session_store;
}

WebView::FaviconStore& Application::favicon_store(WebView::IsPrivate is_private)
{
    auto& self = static_cast<Application&>(the());
    if (is_private == WebView::IsPrivate::No)
        return *self.m_favicon_store;
    if (!self.m_private_favicon_store)
        self.m_private_favicon_store = WebView::FaviconStore::create();
    return *self.m_private_favicon_store;
}

void Application::create_platform_options(WebView::BrowserOptions&, WebView::RequestServerOptions&, WebView::WebContentOptions& web_content_options)
{
    // Hardware-proven requirement on Haiku: PathFontProvider finds no UiMonospace and FontPlugin VERIFYs
    // (Services/HeadlessShot/main.cpp:26-32).
    web_content_options.force_fontconfig = WebView::ForceFontconfig::Yes;
}

status_t Application::be_application_thread_entry(void* data)
{
    auto& self = *static_cast<Application*>(data);
    auto* be_application = new LadybirdBApplication(&self.m_be_application_status);
    auto status = self.m_be_application_status;
    release_sem(self.m_be_application_ready);
    if (status != B_OK) {
        delete be_application;
        return status;
    }
    be_application->Run();
    // ~BApplication force-quits any window still open (src/kits/app/Application.cpp:318), which drops the
    // PageViews' surface references while the app_server link is still alive.
    delete be_application;
    return B_OK;
}

ErrorOr<void> Application::start_haiku_application()
{
    // initialize() created the loop on this thread (WebView::Application::initialize, Application.cpp:696-697).
    s_core_loop = &Core::EventLoop::current();
    s_core_thread = find_thread(nullptr);
    s_core_accepting.store(true);

    m_be_application_ready = create_sem(0, "ladybird be_app ready");
    if (m_be_application_ready < B_OK)
        return Error::from_errno(ENOMEM);

    m_be_application_thread = spawn_thread(be_application_thread_entry, "ladybird be_app", B_DISPLAY_PRIORITY, this);
    if (m_be_application_thread < B_OK) {
        delete_sem(m_be_application_ready);
        return Error::from_string_literal("Unable to spawn the BApplication thread");
    }
    resume_thread(m_be_application_thread);

    while (acquire_sem(m_be_application_ready) == B_INTERRUPTED) { }
    delete_sem(m_be_application_ready);
    m_be_application_ready = -1;

    if (m_be_application_status != B_OK) {
        status_t ignored;
        wait_for_thread(m_be_application_thread, &ignored);
        m_be_application_thread = -1;
        s_core_accepting.store(false);
        warnln("Ladybird: cannot connect to the app_server ({}). Use --headless when there is no display.", strerror(m_be_application_status));
        return Error::from_errno(m_be_application_status);
    }
    return {};
}

void Application::stop_haiku_application()
{
    s_core_accepting.store(false);
    s_core_has_exited.store(true);
    if (m_be_application_thread < B_OK)
        return;
    be_app_messenger.SendMessage(B_QUIT_REQUESTED); // LadybirdBApplication::QuitRequested() now returns true
    status_t ignored;
    while (wait_for_thread(m_be_application_thread, &ignored) == B_INTERRUPTED) { }
    m_be_application_thread = -1;
}

WindowModel& Application::new_window(Vector<URL::URL> const& initial_urls, Optional<Web::HTML::PreparedNavigationDescriptor> initial_navigation, WebView::IsPrivate is_private)
{
    VERIFY(is_core_thread());
    auto id = m_next_window_id++;
    auto model = WindowModel::create(id, is_private);
    auto& model_ref = *model;
    m_windows.set(id, move(model));
    m_window_activation_order.append(id);

    if (initial_navigation.has_value()) {
        model_ref.create_new_tab(Web::HTML::ActivateTab::Yes).view().load(initial_navigation.release_value());
    } else {
        for (size_t i = 0; i < initial_urls.size(); ++i)
            model_ref.new_tab_from_url(initial_urls[i], i == 0 ? Web::HTML::ActivateTab::Yes : Web::HTML::ActivateTab::No);
    }
    if (model_ref.tab_count() == 0)
        model_ref.new_tab_from_url(settings().new_tab_page_url(), Web::HTML::ActivateTab::Yes);

    model_ref.show();
    return model_ref;
}

WindowModel* Application::window_model(u64 id)
{
    auto it = m_windows.find(id);
    if (it == m_windows.end())
        return nullptr;
    return it->value.ptr();
}

WindowModel* Application::active_window_if_any() const
{
    if (m_window_activation_order.is_empty())
        return nullptr;
    auto it = m_windows.find(m_window_activation_order.last());
    if (it == m_windows.end())
        return nullptr;
    return it->value.ptr();
}

void Application::set_active_window(u64 id)
{
    if (!m_windows.contains(id))
        return;
    m_window_activation_order.remove_all_matching([id](u64 candidate) { return candidate == id; });
    m_window_activation_order.append(id);
}

void Application::window_model_closed(u64 id)
{
    VERIFY(is_core_thread());
    m_window_activation_order.remove_all_matching([id](u64 candidate) { return candidate == id; });
    // Note whether the window that is going away was private, before the model is taken.
    bool closed_was_private = false;
    if (auto* model = window_model(id))
        closed_was_private = model->is_private() == WebView::IsPrivate::Yes;
    // The model may be the caller; destroy it on the next turn of the loop, after its stack frame is gone.
    if (auto model = m_windows.take(id); model.has_value())
        Core::deferred_invoke([model = model.release_value()] { });

    // When the last private window closes, drop the ephemeral session so cookies/storage set in it cannot be
    // picked up by a private window opened later. The views own the session until their deferred deletion above,
    // so the in-memory jars are released once those views are gone.
    if (closed_was_private) {
        bool any_private_left = false;
        for (auto const& entry : m_windows) {
            if (entry.value->is_private() == WebView::IsPrivate::Yes) {
                any_private_left = true;
                break;
            }
        }
        if (!any_private_left)
            reset_private_browsing_session();
    }

    // Closing the last window ends the process, as Qt's quit-on-last-window does.
    if (m_windows.is_empty())
        begin_shutdown();
}

void Application::open_file(URL::URL const& url)
{
    if (auto* window = active_window_if_any()) {
        window->new_tab_from_url(url, Web::HTML::ActivateTab::Yes);
        window->activate();
        return;
    }
    new_window({ url });
}

void Application::show_downloads()
{
    VERIFY(is_core_thread());
    if (!m_download_manager)
        m_download_manager = adopt_own(*new DownloadManager());
    m_download_manager->show();
}

void Application::downloads_window_closed()
{
    VERIFY(is_core_thread());
    m_download_manager = nullptr; // destroys the manager; its FileDownloaderObserver base unregisters it
}

void Application::request_quit()
{
    if (m_quitting)
        return;
    if (file_downloader().has_unresumable_downloads()) {
        // Mirrors Qt's confirm_stop_active_downloads (UI/Qt/Application.cpp:685-707), asynchronously: the window
        // shows a BAlert and posts quit_confirmed() back only if the user accepts.
        if (auto* window = active_window_if_any()) {
            window->confirm_quit("Downloads in progress cannot be resumed after Ladybird quits."sv);
            return;
        }
    }
    quit_confirmed();
}

void Application::quit_confirmed()
{
    if (m_quitting)
        return;
    m_quitting = true;

    file_downloader().pause_active_downloads(); // as UI/Qt/Application.cpp
    // Before the windows close, or the session is persisted as "closed windows". The session store moved from
    // WebView::Application's BrowsingSession onto the UI at the tag; it is now reached through session_store().
    session_store(WebView::IsPrivate::No).application_quitting();

    if (m_windows.is_empty()) {
        begin_shutdown();
        return;
    }
    Vector<u64> ids;
    for (auto const& entry : m_windows)
        ids.append(entry.key);
    for (auto id : ids) {
        if (auto* model = window_model(id))
            model->close_for_quit(); // ends in window_model_closed(), the last of which calls begin_shutdown()
    }
}

void Application::begin_shutdown()
{
    VERIFY(is_core_thread());
    // On Haiku helpers exit only when their IPC socket closes: die_with_parent is Linux-only
    // (LibCore/Process.cpp:325-330, 370-373) and the ProcessReaper is macOS-only (LibWebView/Process.cpp:142-172).
    // Record who they are now, while the ProcessManager still exists, so main() can reap them with a bound.
    m_helper_pids_at_shutdown = helper_pids();
    s_core_accepting.store(false);
    // Queued behind the deferred tab and window destructions (WindowModel::definitely_close_tab,
    // window_model_closed), so every ViewImplementation is destroyed -- closing its page -- before the loop stops.
    // process_did_exit() stops respawning once exit is requested (Application.cpp:2107-2110).
    Core::deferred_invoke([] { Core::EventLoop::current().quit(0); });
}

Vector<pid_t> Application::helper_pids()
{
    Vector<pid_t> pids;
    process_manager().for_each_process([&](WebView::Process& process) {
        if (process.type() != WebView::ProcessType::Browser)
            pids.append(process.pid());
    });
    return pids;
}

Optional<WebView::ViewImplementation&> Application::active_web_view() const
{
    if (auto* window = active_window_if_any(); window && window->current_tab())
        return window->current_tab()->view();
    return {};
}

Optional<WebView::ViewImplementation&> Application::open_blank_new_tab(Web::HTML::ActivateTab activate_tab, WebView::ViewImplementation const*, MayBePrivate) const
{
    auto& self = const_cast<Application&>(*this);
    if (auto* window = active_window_if_any())
        return window->create_new_tab(activate_tab).view();
    auto& window = self.new_window({ settings().new_tab_page_url() });
    return window.current_tab()->view();
}

void Application::open_url_in_new_tab(URL::URL const& url, Web::HTML::ActivateTab activate_tab, WebView::ViewImplementation const*) const
{
    if (auto* window = active_window_if_any()) {
        window->new_tab_from_url(url, activate_tab);
        return;
    }
    const_cast<Application&>(*this).new_window({ url });
}

void Application::open_urls_in_new_tabs(ReadonlySpan<URL::URL> urls) const
{
    if (urls.is_empty())
        return;
    auto* window = active_window_if_any();
    if (!window) {
        const_cast<Application&>(*this).new_window(Vector<URL::URL> { urls });
        return;
    }
    for (auto const& url : urls)
        window->new_tab_from_url(url, Web::HTML::ActivateTab::No);
}

void Application::open_url_in_new_window(URL::URL const& url, WebView::IsPrivate is_private)
{
    new_window({ url }, {}, is_private);
}

void Application::open_navigation_in_new_tab(Web::HTML::PreparedNavigationDescriptor navigation, Web::HTML::ActivateTab activate_tab, WebView::ViewImplementation const*) const
{
    if (auto* window = active_window_if_any()) {
        window->create_new_tab(activate_tab).view().load(move(navigation));
        return;
    }
    const_cast<Application&>(*this).new_window({}, move(navigation));
}

void Application::open_navigation_in_new_window(Web::HTML::PreparedNavigationDescriptor navigation, WebView::IsPrivate is_private)
{
    new_window({}, move(navigation), is_private);
}

// Launch a separate Ladybird bound to a named profile. The child re-execs this same binary with --profile; the
// engine resolves the profile's own config/data directories and, through BrowserProcess coordination, either owns
// the profile (first launch) or hands its URL to the process that already does. Fire-and-forget: the child is an
// independent browser process, not one of our IPC helpers.
void Application::launch_profile_window(ByteString profile_name)
{
    VERIFY(is_core_thread());
    profile_name = ByteString { StringView { profile_name }.trim_whitespace() };
    if (profile_name.is_empty())
        return;

    auto executable = Core::System::current_executable_path();
    if (executable.is_error()) {
        warnln("Ladybird: cannot find own executable to open a profile window: {}", executable.error());
        return;
    }

    Vector<ByteString> arguments;
    arguments.append("--profile");
    arguments.append(profile_name);
    arguments.append("about:newtab");
    if (auto process = Core::Process::spawn(executable.value(), arguments.span()); process.is_error())
        warnln("Ladybird: could not launch profile '{}': {}", profile_name, process.error());
}

void Application::display_error_dialog(StringView error_message) const
{
    warnln("{}", error_message);
    // initialize() can report errors before the BApplication exists (or under --headless); stderr is all there is then.
    if (!be_app)
        return;
    // Go(nullptr) is asynchronous: the BAlert runs its own looper and deletes itself, so Core never blocks.
    auto* alert = new BAlert("Ladybird", ByteString { error_message }.characters(), "OK", nullptr, nullptr, B_WIDTH_AS_USUAL, B_WARNING_ALERT);
    alert->Go(nullptr);
}

void Application::on_devtools_enabled() const
{
    WebView::Application::on_devtools_enabled(); // keep the base behavior (updates the toggle action's label)
    notify_devtools_state(true);
}

void Application::on_devtools_disabled() const
{
    WebView::Application::on_devtools_disabled();
    notify_devtools_state(false);
}

// Tell the active window the DevTools server just started or stopped, so it can show the loopback address. The
// server binds 127.0.0.1 only (LibDevTools/DevToolsServer.cpp), so the address is always on this machine.
void Application::notify_devtools_state(bool enabled) const
{
    auto* window = active_window_if_any();
    if (window == nullptr)
        return;
    BMessage status(kMsgDevToolsStatus);
    status.AddBool("enabled", enabled);
    if (enabled)
        status.AddInt32("port", static_cast<int32>(browser_options().devtools_port.value_or(WebView::default_devtools_port)));
    window->send_to_window(status);
}

namespace {

// Opens an external-scheme URL through Haiku's registered handler. Haiku models each scheme as the MIME type
// "application/x-vnd.Be.URL.<scheme>"; be_roster launches that type's preferred application with the URL as its
// argument. launch() runs on the Core thread (the engine calls it after on_complete(true)); be_roster is a
// thread-safe messenger to the registrar.
class HaikuExternalURLHandler final : public WebView::ExternalURLHandler {
public:
    HaikuExternalURLHandler(ByteString mime_type, String application_name)
        : WebView::ExternalURLHandler(move(application_name), false)
        , m_mime_type(move(mime_type))
    {
    }

    virtual void launch(URL::URL const& url, LaunchCallback callback) const override
    {
        bool launched = false;
        if (be_roster) {
            auto serialized = url.to_byte_string();
            char* argv = const_cast<char*>(serialized.characters());
            status_t status = be_roster->Launch(m_mime_type.characters(), 1, &argv);
            launched = status == B_OK || status == B_ALREADY_RUNNING;
        }
        callback(launched);
    }

private:
    ByteString m_mime_type;
};

}

// mailto:, and any scheme Haiku has a registered handler for, are opened by that application, not by us. If no
// application is registered the callback gets nullptr and the engine shows its own "no application" dialog.
void Application::resolve_external_url_handler(URL::URL const& url, WebView::ExternalURLHandlerCallback callback) const
{
    auto mime_type = ByteString::formatted("application/x-vnd.Be.URL.{}", url.scheme());
    RefPtr<WebView::ExternalURLHandler> handler;
    if (be_roster) {
        entry_ref ref;
        if (be_roster->FindApp(mime_type.characters(), &ref) == B_OK) {
            auto name = String::from_utf8(StringView { ref.name, strlen(ref.name) });
            handler = adopt_ref(*new HaikuExternalURLHandler(move(mime_type), name.is_error() ? String {} : name.release_value()));
        }
    }
    callback(move(handler));
}

// Haiku has one system clipboard; there is no X11-style selection buffer.
bool Application::supports_clipboard_type(ClipboardType type) const
{
    return type == ClipboardType::Text;
}

Utf16String Application::clipboard_text(ClipboardType) const
{
    for (auto const& representation : clipboard_item().system_clipboard_representations) {
        if (representation.name != "text/plain"sv)
            continue;
        if (auto const* data = representation.data.get_pointer<ByteString>())
            return Utf16String::from_utf8(*data);
    }
    return {};
}

void Application::set_clipboard_text(String text, ClipboardType)
{
    Web::Clipboard::SystemClipboardItem item;
    item.system_clipboard_representations.append({ .name = "text/plain"_string, .data = text.to_byte_string() });
    insert_clipboard_item(move(item));
}

Web::Clipboard::SystemClipboardItem Application::clipboard_item() const
{
    // No BApplication (headless runs of this binary): fall back to the in-process clipboard.
    if (!be_clipboard)
        return WebView::Application::clipboard_item();
    Web::Clipboard::SystemClipboardItem item;
    if (!be_clipboard->Lock())
        return item;
    if (auto* data = be_clipboard->Data()) {
        char* name = nullptr;
        type_code type;
        for (int32 i = 0; data->GetInfo(B_MIME_TYPE, i, &name, &type) == B_OK; ++i) {
            void const* bytes = nullptr;
            ssize_t size = 0;
            if (data->FindData(name, B_MIME_TYPE, &bytes, &size) != B_OK)
                continue;
            auto mime = String::from_utf8(StringView { name, strlen(name) });
            if (mime.is_error())
                continue;
            // Haiku text producers store "text/plain" without a trailing NUL; tolerate one if present.
            auto length = static_cast<size_t>(size);
            if (length > 0 && static_cast<char const*>(bytes)[length - 1] == '\0')
                --length;
            item.system_clipboard_representations.append({ .name = mime.release_value(), .data = ByteString { static_cast<char const*>(bytes), length } });
        }
    }
    be_clipboard->Unlock();
    // BClipboard carries bytes only, so SelectedFile representations never reach it: insert_clipboard_item() keeps
    // them in the base class's in-process item. Merge them back so a pasted file still arrives.
    auto in_process_item = WebView::Application::clipboard_item();
    for (auto& representation : in_process_item.system_clipboard_representations) {
        if (representation.data.has<Web::HTML::SelectedFile>())
            item.system_clipboard_representations.append(move(representation));
    }
    return item;
}

void Application::insert_clipboard_item(Web::Clipboard::SystemClipboardItem item)
{
    if (!be_clipboard || !be_clipboard->Lock()) {
        WebView::Application::insert_clipboard_item(move(item));
        return;
    }
    be_clipboard->Clear();
    if (auto* data = be_clipboard->Data()) {
        for (auto const& representation : item.system_clipboard_representations) {
            // SelectedFile representations only come from desktop file copies (SystemClipboard.h:23-29); BClipboard
            // carries bytes, so they stay in-process through the base class below.
            auto const* bytes = representation.data.get_pointer<ByteString>();
            if (!bytes)
                continue;
            data->AddData(representation.name.to_byte_string().characters(), B_MIME_TYPE, bytes->characters(), bytes->length());
            // "Copy Image" hands us PNG bytes (ViewImplementation.cpp CopyImage). Native Haiku apps (ShowImage,
            // WonderBrush) paste an archived BBitmap under "image/bitmap", not raw PNG, so decode it once with the
            // Translation Kit and add that representation too.
            if (representation.name == "image/png"sv) {
                BMemoryIO source(bytes->characters(), bytes->length());
                if (BBitmap* bitmap = BTranslationUtils::GetBitmap(&source)) {
                    BMessage archive;
                    if (bitmap->Archive(&archive, true) == B_OK)
                        data->AddMessage("image/bitmap", &archive);
                    delete bitmap;
                }
            }
        }
        be_clipboard->Commit();
    }
    be_clipboard->Unlock();
    WebView::Application::insert_clipboard_item(move(item));
}

}

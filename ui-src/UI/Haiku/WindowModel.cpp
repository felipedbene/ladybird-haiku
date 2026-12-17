/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <AK/OwnPtr.h>
#include <LibURL/InternalURLs.h>
#include <LibCore/EventLoop.h>
#include <LibURL/URL.h>
#include <AK/HashMap.h>
#include <LibWebView/BrowsingSession.h>
#include <UI/Haiku/Application.h>
#include <UI/Haiku/SessionStore.h>
#include <UI/Haiku/BrowserWindow.h>
#include <UI/Haiku/Messages.h>
#include <UI/Haiku/Tab.h>
#include <UI/Haiku/WindowModel.h>

#include <Message.h>

namespace Ladybird {

static u64 s_next_tab_id = 1;
static Gfx::IntSize default_viewport_size() { return { 1024, 700 }; }

NonnullOwnPtr<WindowModel> WindowModel::create(u64 id, WebView::IsPrivate is_private)
{
    return adopt_own(*new WindowModel(id, is_private));
}

WindowModel::WindowModel(u64 id, WebView::IsPrivate is_private)
    : m_id(id)
    , m_is_private(is_private)
{
    VERIFY(Application::is_core_thread());
    // Constructing a BWindow off its own thread is the normal Haiku pattern (apps build windows on the main thread
    // before Run()). Its looper thread starts in Show().
    auto* window = new BrowserWindow(BRect(80, 60, 80 + default_viewport_size().width() - 1, 60 + default_viewport_size().height() + 60), id, is_private == WebView::IsPrivate::Yes);
    m_window = BMessenger(window);
    m_window_for_show = window;

    register_with_session_store();
}

SessionStore& WindowModel::session_store()
{
    return Application::session_store(m_is_private);
}

// As Qt BrowserWindow::register_window_with_session_store(): the window takes a SessionWindowId the first time, so
// its tabs can be recorded against it. With the in-memory store this is best-effort (no persistence yet, #55).
void WindowModel::register_with_session_store()
{
    if (m_session_window_id.has_value())
        return;
    if (auto id = session_store().window_opened(); id.is_error())
        dbgln("Unable to register the window with the session store: {}", id.error());
    else
        m_session_window_id = id.value();
}

// As Qt BrowserWindow::tab_opened wiring: record the tab against the window and remember its SessionTabId so the
// close path can hand it to tab_closed() for the recently-closed/reopen flow.
void WindowModel::register_tab_with_session_store(u64 tab_id, URL::URL const& initial_url, Web::HTML::ActivateTab activate_tab)
{
    if (!m_session_window_id.has_value())
        return;
    SessionStore::TabOpened opened {
        .window_id = m_session_window_id,
        .initial_url = initial_url,
        .insertion_index = {},
        .is_active = activate_tab == Web::HTML::ActivateTab::Yes ? SessionStore::IsActive::Yes : SessionStore::IsActive::No,
    };
    if (auto id = session_store().tab_opened(move(opened)); id.is_error())
        dbgln("Unable to register the new tab with the session store: {}", id.error());
    else
        m_session_tab_ids.set(tab_id, id.value());
}

WindowModel::~WindowModel()
{
    VERIFY(Application::is_core_thread());
}

void WindowModel::show()
{
    if (m_shown)
        return;
    m_shown = true;
    // The only dereference of the BWindow from the Core thread: before its looper runs, so nothing races it.
    exchange(m_window_for_show, nullptr)->Show();
}

void WindowModel::activate()
{
    BMessage message(kMsgTabActivated);
    if (auto* tab = current_tab())
        message.AddUInt64("tab", tab->id());
    message.AddBool("activate_window", true);
    send_to_window(message);
}

// Never blocks on a window that has quit: SendMessage fails with B_BAD_PORT_ID. Windows never wait for the Core
// thread, so the (default, unbounded) timeout cannot deadlock while the window is alive.
void WindowModel::send_to_window(BMessage& message)
{
    if (m_window.IsValid())
        m_window.SendMessage(&message);
}

void WindowModel::confirm_quit(StringView reason)
{
    BMessage message(kMsgConfirmQuit);
    message.AddString("reason", ByteString { reason }.characters());
    send_to_window(message);
}

Optional<size_t> WindowModel::index_of(u64 tab_id) const
{
    for (size_t i = 0; i < m_tabs.size(); ++i) {
        if (m_tabs[i]->id() == tab_id)
            return i;
    }
    return {};
}

Tab* WindowModel::tab(u64 tab_id) const
{
    auto index = index_of(tab_id);
    return index.has_value() ? m_tabs[*index].ptr() : nullptr;
}

Tab* WindowModel::current_tab() const
{
    return m_current_tab_id.has_value() ? tab(*m_current_tab_id) : nullptr;
}

void WindowModel::for_each_tab(Function<void(Tab&)> callback) const
{
    for (auto const& tab : m_tabs)
        callback(*tab);
}

Tab& WindowModel::create_new_tab(Web::HTML::ActivateTab activate_tab, Optional<WebView::CanonicalTraversable&> traversable)
{
    VERIFY(Application::is_core_thread());
    // A new tab starts at the size of the tab it sits next to; its PageView corrects it on attach.
    auto viewport = default_viewport_size();
    if (auto* current = current_tab())
        viewport = current->view().viewport();

    auto tab = make<Tab>(*this, s_next_tab_id++, viewport, traversable);
    auto& tab_ref = *tab;
    m_tabs.append(move(tab));

    register_tab_with_session_store(tab_ref.id(), tab_ref.view().url(), activate_tab);

    // Hand the window one reference to the shared surface, adopted by the PageView on arrival.
    auto surface = tab_ref.view().surface_ref();
    surface->ref();
    BMessage message(kMsgTabAdded);
    message.AddUInt64("tab", tab_ref.id());
    message.AddUInt64("view", tab_ref.view().view_id());
    message.AddPointer("surface", surface.ptr());
    if (!m_window.IsValid() || m_window.SendMessage(&message) != B_OK)
        surface->unref();

    if (activate_tab == Web::HTML::ActivateTab::Yes || !m_current_tab_id.has_value())
        this->activate_tab(tab_ref.id());
    return tab_ref;
}

Tab& WindowModel::new_tab_from_url(URL::URL const& url, Web::HTML::ActivateTab activate_tab)
{
    auto& tab = create_new_tab(activate_tab);
    tab.view().load(url);
    return tab;
}

void WindowModel::show_history()
{
    VERIFY(Application::is_core_thread());
    if (!activate_tab_with_url(URL::about_history()))
        new_tab_from_url(URL::about_history(), Web::HTML::ActivateTab::Yes);
}

void WindowModel::activate_tab(u64 tab_id)
{
    auto* tab = this->tab(tab_id);
    if (!tab)
        return;
    if (auto* previous = current_tab(); previous && previous != tab)
        previous->view().set_system_visibility_state(Web::HTML::VisibilityState::Hidden);
    m_current_tab_id = tab_id;
    tab->view().set_system_visibility_state(Web::HTML::VisibilityState::Visible);

    if (auto session_tab_id = m_session_tab_ids.get(tab_id); session_tab_id.has_value())
        session_store().active_tab_changed(*session_tab_id);

    BMessage message(kMsgTabActivated);
    message.AddUInt64("tab", tab_id);
    send_to_window(message);
    tab->publish_chrome_state();
}

bool WindowModel::activate_tab_with_url(URL::URL const& url)
{
    for (auto const& tab : m_tabs) {
        if (tab->view().url() == url) {
            activate_tab(tab->id());
            return true;
        }
    }
    return false;
}

bool WindowModel::definitely_close_tab(u64 tab_id, Function<void()> close)
{
    auto index = index_of(tab_id);
    if (!index.has_value())
        return false;

    // Nullable owner: the deferred closure below releases it explicitly (NonnullOwnPtr has no nullptr assignment).
    OwnPtr<Tab> tab = m_tabs.take(*index);
    // Record the close against the session store so the tab joins the recently-closed list. The session tab id
    // now lives in the model (upstream removed ViewImplementation::session_tab_id and the store moved to the UI).
    // The private window's store is its own ephemeral in-memory one, so this is safe for both kinds.
    if (auto session_tab_id = m_session_tab_ids.take(tab_id); session_tab_id.has_value()) {
        // As Qt BrowserWindow::definitely_close_tab.
        SessionStore::TabClosed closed { .tab_id = *session_tab_id, .closed_at = UnixDateTime::now() };
        if (auto result = session_store().tab_closed(move(closed)); result.is_error())
            dbgln("Unable to record the closed tab in the session store: {}", result.error());
    }

    BMessage removed(kMsgTabRemoved);
    removed.AddUInt64("tab", tab_id);
    send_to_window(removed);

    // The view's own callbacks may be on the stack (on_close); destroy it on the next turn.
    Core::deferred_invoke([close = move(close), tab = move(tab)]() mutable {
        if (close)
            close();
        tab = nullptr;
    });

    if (m_current_tab_id == tab_id) {
        m_current_tab_id = {};
        if (!m_tabs.is_empty())
            activate_tab(m_tabs[min(*index, m_tabs.size() - 1)]->id());
    }
    if (m_tabs.is_empty())
        finish_close();
    return true;
}

void WindowModel::request_close_tab(u64 tab_id)
{
    if (auto* tab = this->tab(tab_id))
        tab->request_close();
}

void WindowModel::request_close_current_tab()
{
    if (auto* tab = current_tab())
        tab->request_close();
}

void WindowModel::request_close_window()
{
    m_closing = true;
    Vector<u64> ids;
    for (auto const& tab : m_tabs)
        ids.append(tab->id());
    for (auto id : ids)
        request_close_tab(id);
}

void WindowModel::close_for_quit()
{
    m_closing = true;
    while (!m_tabs.is_empty()) {
        auto& tab = *m_tabs.last();
        auto close = tab.view().prepare_for_immediate_close();
        definitely_close_tab(tab.id(), move(close));
    }
}

void WindowModel::finish_close()
{
    if (m_closed)
        return;
    m_closed = true;
    BMessage message(kMsgCloseWindowNow);
    send_to_window(message);
    Application::the().window_model_closed(m_id); // may destroy this model on the next loop turn
}

}

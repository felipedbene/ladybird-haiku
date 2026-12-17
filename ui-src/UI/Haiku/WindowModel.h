/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

#include <AK/Function.h>
#include <AK/HashMap.h>
#include <AK/NonnullOwnPtr.h>
#include <AK/Optional.h>
#include <AK/Vector.h>
#include <LibURL/URL.h>
#include <LibWebCommon/HTML/ActivateTab.h>
#include <LibWebView/BrowsingSession.h>
#include <LibWebView/Forward.h>
#include <UI/Haiku/SessionStore.h>

#include <Messenger.h>

class BMessage;

namespace Ladybird {

class BrowserWindow;
class Tab;

// The Core-side controller of one browser window: owns its Tabs and mirrors the tab API of Qt's BrowserWindow
// (create_new_tab, new_tab_from_url, definitely_close_tab). [C] only. It talks to its BrowserWindow (a BWindow on
// its own looper thread) only through a BMessenger, and never dereferences the BWindow after showing it, because a
// BWindow deletes itself once it quits.
class WindowModel {
public:
    AK_ALLOC_WITH_KMALLOC;

    static NonnullOwnPtr<WindowModel> create(u64 id, WebView::IsPrivate = WebView::IsPrivate::No);
    ~WindowModel();

    u64 id() const { return m_id; }
    // Whole-window privacy: every tab's WebViewBridge is created for this session kind, so a private window's
    // tabs (and the popups they spawn) share one ephemeral session and never touch the on-disk one.
    WebView::IsPrivate is_private() const { return m_is_private; }

    void show();
    void activate();
    void send_to_window(BMessage&);
    void confirm_quit(StringView reason);

    Tab& create_new_tab(Web::HTML::ActivateTab, Optional<WebView::CanonicalTraversable&> = {});
    Tab& new_tab_from_url(URL::URL const&, Web::HTML::ActivateTab);

    // Open the browsing-history page (about:history, the LibWebView HistoryUI WebUI). Reuses an open
    // about:history tab if one exists, otherwise opens a new one -- as WebView::Application does for the
    // same command (Application.cpp:2592-2593). [C] only.
    void show_history();

    // Removes the tab now; its view is destroyed on the next loop turn, after `close` (if any) has run
    // (Qt: remove_tab + deleteLater + deferred_invoke(request_close), BrowserWindow.cpp:774-797, Tab.cpp:1696-1700).
    bool definitely_close_tab(u64 tab_id, Function<void()> close = {});
    void request_close_tab(u64 tab_id);
    void request_close_current_tab();
    void request_close_window(); // the window's close box: every tab gets Qt's request_close() treatment
    void close_for_quit();       // explicit application quit: close every tab immediately

    void activate_tab(u64 tab_id);
    bool activate_tab_with_url(URL::URL const&);
    Tab* current_tab() const;
    Tab* tab(u64 tab_id) const;
    size_t tab_count() const { return m_tabs.size(); }
    void for_each_tab(Function<void(Tab&)>) const;

private:
    explicit WindowModel(u64 id, WebView::IsPrivate);

    Optional<size_t> index_of(u64 tab_id) const;
    void finish_close();

    // Session-store bookkeeping. Upstream 2026.51.1 removed ViewImplementation::session_tab_id() and moved the
    // store onto the UI (Application::session_store), so the model now owns the window/tab session ids itself
    // (Qt keeps the per-tab id on its Tab; here it lives beside m_tabs). Registered against the in-memory store
    // so the recently-closed/reopen-tab flow keeps working; persistent restore is #55.
    SessionStore& session_store();
    void register_with_session_store();
    void register_tab_with_session_store(u64 tab_id, URL::URL const& initial_url, Web::HTML::ActivateTab);

    u64 m_id { 0 };
    WebView::IsPrivate m_is_private { WebView::IsPrivate::No };
    BMessenger m_window;
    BrowserWindow* m_window_for_show { nullptr }; // used once by show(), never dereferenced afterwards
    bool m_shown { false };
    Vector<NonnullOwnPtr<Tab>> m_tabs;
    Optional<u64> m_current_tab_id;
    bool m_closing { false };
    bool m_closed { false };

    Optional<SessionWindowId> m_session_window_id;
    HashMap<u64, SessionTabId> m_session_tab_ids; // UI tab id -> session tab id
};

}

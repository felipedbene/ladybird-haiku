/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

#include <AK/ByteString.h>
#include <AK/NonnullOwnPtr.h>
#include <AK/Optional.h>
#include <AK/String.h>
#include <AK/Function.h>
#include <AK/HashMap.h>
#include <AK/Vector.h>
#include <LibGfx/Forward.h>
#include <LibWebCommon/Forward.h>
#include <LibWebView/Forward.h>
#include <UI/Haiku/WebViewBridge.h>
#include <UI/Haiku/Messages.h>

#include <AK/OwnPtr.h>
#include <LibWebView/Autocomplete.h>

#include <LibGfx/Point.h>
#include <LibWebView/ContextMenuRequest.h>

namespace Web::HTML {
struct FileFilter;
}

class BMessage;

namespace Ladybird {

class WindowModel;

// One browser tab. [C] only: owns the tab's WebViewBridge, wires its chrome callbacks, and reports to its window
// with BMessages. It never touches a BView. Mirrors the Core-relevant half of UI/Qt/Tab.cpp.
class Tab {
public:
    AK_ALLOC_WITH_KMALLOC;

    Tab(WindowModel&, u64 id, Gfx::IntSize initial_viewport, Optional<WebView::CanonicalTraversable&> = {});
    ~Tab();

    u64 id() const { return m_id; }
    WebViewBridge& view() { return *m_view; }
    WebViewBridge const& view() const { return *m_view; }

    void navigate_from_user_input(String const&); // the location field's Enter (Qt Tab.cpp:1295-1317, URL case)
    void query_autocomplete(u64 token, String query); // the location field was edited; ask the engine for suggestions
    void cancel_autocomplete();                        // the field lost focus or a navigation began
    void go_back();
    void go_forward();
    void reload_or_stop();
    void request_close();                       // Qt Tab.cpp:1691-1711

    // Find in page (issue #7). Driven from the window's find bar; match counts arrive via on_find_in_page
    // and are forwarded to the window as kMsgFindResult.
    void find_in_page(ByteString const& query, bool match_case);
    void find_in_page_next();
    void find_in_page_previous();
    void find_in_page_end();

    // Issue #7 DevTools/console track. view_source() asks WebContent for the highlighted page source; the engine
    // opens it in a new tab itself (WebContentPage::did_get_highlighted_source -> Application::open_blank_new_tab).
    // js_console_input() runs one line at the page's console REPL; its result returns through on_received_js_console_result.
    void view_source();
    void js_console_input(String const&);

    // Replies from the window's dialogs. Stale ids (a dialog dismissed meanwhile) are ignored.
    void alert_closed(u64 dialog_id);
    void confirm_closed(u64 dialog_id, bool accepted);
    void prompt_closed(u64 dialog_id, Optional<String> text);
    // Reply from the window's native <select> dropdown; {} means the menu closed without a choice.
    void select_dropdown_closed(Optional<u32> selected_id);

    // The window's BFilePanel answering <input type=file>, with the chosen paths (empty if the user cancelled).
    void file_picker_closed(u64 picker_id, Vector<ByteString> paths);

    // Replies from the window's native color picker (<input type=color>). Stale ids are ignored.
    void color_picker_changed(u64 picker_id, Gfx::Color color);
    void color_picker_closed(u64 picker_id, Optional<Gfx::Color> color);

    // Title, URL, back/forward and loading state, sent when the tab becomes the window's current tab.
    void publish_chrome_state();

    // Toggle the page's mute state from the tab strip speaker glyph; republishes the audio indicator.
    void toggle_mute();

    // Run the context-menu action the window's BPopUpMenu selection picked. index is the slot the most recent
    // handle_context_menu_request() assigned; kind is carried for wire compatibility with the window's reply and is
    // not used (a tab shows one context menu at a time, so the index alone resolves the action).
    void activate_context_menu_action(ContextMenuKind, i32 index);

    // Back/forward long-press (or right-click) menus. direction is -1 (back) or +1 (forward); x/y is the screen
    // point the window should drop the menu at, carried round-trip so the reply can place it. Builds the menu from
    // this tab's session history (ViewImplementation::session_history_traversal_items) and sends it to the
    // window as kMsgHistoryMenu. traverse_history_to_step() answers a chosen item.
    void request_history_menu(i32 direction, float x, float y);
    void traverse_history_to_step(i32 step);

    // Reply from the window's external-URL confirm dialog; invokes the engine's parked completion callback.
    void external_url_confirmation_closed(u64 request_id, bool accepted);

private:
    enum class DialogType : u8 {
        None,
        Alert,
        Confirm,
        Prompt,
    };

    void install_view_callbacks();
    // Build a native context menu from one WebView::ContextMenuRequest. The engine no longer hands the chrome a
    // prebuilt WebView::Menu (the Action/Menu data model was removed upstream, commit f459ca4394); instead the view
    // reports a populated ContextMenuRequest through ViewImplementation::did_request_context_menu, which WebViewBridge
    // forwards here via on_context_menu_request. This serialises an item tree into a BMessage the window turns into a
    // BPopUpMenu, and records a parallel action closure per item in m_context_menu_actions; a selection posts back to
    // activate_context_menu_action on this (Core) thread. Models UI/Qt/ContextMenus.cpp.
    void handle_context_menu_request(WebView::ContextMenuRequest const&);
    void send(BMessage&);
    void publish_title();
    ByteString display_title();
    void publish_url();
    void publish_navigation_state();
    void publish_loading_state();
    void publish_favicon(Optional<Gfx::Bitmap const&>);
    void publish_audio_state();
    void publish_find_result(size_t current_match_index, Optional<size_t> const& total_match_count);
    void publish_crash_state(bool active);
    void publish_autocomplete(u64 token, Vector<WebView::AutocompleteSuggestion> const&, bool final);
    void discard_pending_dialog_after_crash();
    void show_dialog(DialogType, Utf16String const& message, Utf16String const& default_text = {});
    void resolve_pending_dialog(bool accepted);
    void request_file_picker(Web::HTML::FileFilter const&, Web::HTML::AllowMultipleFiles);
    void resolve_pending_file_picker();
    void request_select_dropdown(Gfx::IntPoint content_position, i32 minimum_width, Vector<Web::HTML::SelectItem> items);
    void resolve_pending_color_picker();
    void resolve_pending_external_url_requests();

    WindowModel& m_model;
    u64 m_id { 0 };
    NonnullOwnPtr<WebViewBridge> m_view;
    bool m_already_requested_close { false };
    bool m_suppress_dialogs_until_navigation { false };

    DialogType m_pending_dialog { DialogType::None };
    u64 m_pending_dialog_id { 0 };
    Utf16String m_pending_prompt_text;
    u64 m_next_dialog_id { 1 };

    bool m_file_picker_pending { false };
    u64 m_file_picker_id { 0 };
    u64 m_next_file_picker_id { 1 };

    u64 m_pending_color_picker_id { 0 };
    u64 m_next_color_picker_id { 1 };

    WebView::Autocomplete* m_autocomplete { nullptr };
    u64 m_autocomplete_token { 0 };

    // Action closures for the context menu currently shown, indexed by the "index" the window posts back.
    Vector<Function<void()>> m_context_menu_actions;
    // The engine's request id for the open native <select> dropdown, threaded back into select_dropdown_closed().
    u64 m_select_dropdown_request_id { 0 };
    // Whether the page is currently playing audio, tracked from on_tab_indicator_change(PlayingAudio, visible), which
    // replaced the removed on_audio_play_state_changed callback.
    bool m_audio_playing { false };

    HashMap<u64, Function<void(bool)>> m_pending_external_url_requests;
    u64 m_next_external_url_id { 1 };
};

}

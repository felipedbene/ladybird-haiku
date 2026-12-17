/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

#include <AK/ByteString.h>
#include <AK/Function.h>
#include <AK/HashMap.h>
#include <AK/Vector.h>

#include <UI/Haiku/Bookmarks.h>
#include <UI/Haiku/Messages.h>

#include <InterfaceDefs.h>
#include <Messenger.h>
#include <String.h>
#include <Window.h>

class BButton;
class BCardLayout;
class BFilePanel;
class BRefFilter;
class BMenu;
class BMenuBar;
class BStringView;
class BTextControl;

namespace Ladybird {

class BookmarksBar;
class ConsoleWindow;
class CrashOverlay;
class FindBar;
class LoadProgressView;
class PageView;
class SecurityButton;
class SuggestionWindow;
class Tab;
class TabStrip;
class WindowModel;

// One browser window. [W] only: pure UI on its own looper thread. It holds no LibWebView pointer; every engine
// request is a closure posted to the Core thread that re-resolves its WindowModel and Tab by id, and every engine
// update arrives as a BMessage from the WindowModel.
class BrowserWindow final : public BWindow {
public:
    BrowserWindow(BRect frame, u64 model_id, bool is_private = false);
    virtual ~BrowserWindow() override;

    virtual void MessageReceived(BMessage*) override;
    virtual bool QuitRequested() override;
    virtual void WindowActivated(bool active) override;

private:
    struct TabState {
        PageView* page_view { nullptr };
        double zoom_level { 1.0 };
        ByteString title;
        ByteString url;
        bool can_go_back { false };
        bool can_go_forward { false };
        bool loading { false };
        bool crash_active { false };
        ByteString crash_url;
        CrashOverlay* crash_overlay { nullptr }; // child of page_view; lazily made on first crash

        // Find in page (issue #7). Per-tab query, Match-case flag and the last match counts, so switching
        // tabs restores each tab's own find state in the one shared find bar.
        ByteString find_query;
        bool find_match_case { false };
        bool find_open { false };
        bool find_has_result { false };
        i64 find_current { 0 };
        i64 find_total { -1 };
        bool has_theme_color { false };
        rgb_color theme_color { 0, 0, 0, 255 };
    };

    void post_to_model(Function<void(WindowModel&)>);
    void post_to_tab(u64 tab_id, Function<void(Tab&)>);
    void post_to_current_tab(Function<void(Tab&)>);
    void start_print_current_tab(); // Cmd+P / menu Print (issue #7): full-document screenshot -> BPrintJob

    void add_tab(BMessage const&);
    void remove_tab(u64 tab_id);
    void activate_tab(u64 tab_id, bool activate_window);
    void apply_current_tab_state();
    void set_location_text(ByteString const&);
    void update_security_indicator();
    void open_site_info();
    void focus_and_restore_location();
    void location_text_edited();
    void show_suggestions(BMessage const&);
    void move_suggestion_selection(int direction);
    void choose_suggestion(int row);
    void close_suggestions();
    void clear_file_picker();
    void show_select_dropdown(u64 tab_id, BMessage const& request);
    void show_context_menu(BMessage const&);
    void show_tab_context_menu(BMessage const&);
    void reopen_closed_tab();
    void populate_context_menu(BMenu*, BMessage const& level);
    void show_history_menu(BMessage const&);
    void enter_fullscreen(u64 tab_id);
    void exit_fullscreen(u64 tab_id);
    void update_crash_overlay(TabState&);
    void request_bookmarks();
    void apply_bookmarks(BMessage const&);
    void add_bookmark_for_current_tab();
    void toggle_bookmarks_bar();
    void show_bookmarks_manager();

    void build_menu_bar();
    void open_new_window();
    void show_about_box();
    void route_edit_command(uint32 command);
    enum class ZoomAction { In, Out, Reset };
    void adjust_zoom(ZoomAction);
    void update_zoom_indicator(double zoom_level);

    // Find in page (issue #7).
    void show_find_bar();
    void hide_find_bar();
    void find_query_changed();
    void apply_find_state_to_bar();

    // DevTools / console track (issue #7).
    void show_console_window();                  // Command+Option+J: create-or-raise this window's console
    void reset_console_to_current_tab();         // clear the console and retitle it for the active tab
    void forward_to_console(int32 kind, char const* level, char const* text); // append one line if the console exists
    void open_profile_prompt(); // the "open window in profile" name prompt (profiles, #7)
    void apply_theme_color(TabState const&);

    u64 m_model_id { 0 };
    bool m_is_private { false }; // a private-browsing window: carries a visual marker and an ephemeral session
    Optional<u64> m_current_tab_id;
    HashMap<u64, TabState> m_tabs;
    Vector<ByteString> m_closed_tabs; // recently closed tab URLs; Command+Shift+T pops the newest (issue #7)

    TabStrip* m_tab_strip { nullptr };
    BMenuBar* m_menu_bar { nullptr };
    BButton* m_back_button { nullptr };
    BButton* m_forward_button { nullptr };
    BButton* m_reload_button { nullptr };
    BStringView* m_zoom_indicator { nullptr };
    BTextControl* m_location { nullptr };
    BString m_last_location_text; // what set_location_text() last put in the field; anything else is the user's
    SecurityButton* m_security_button { nullptr }; // scheme indicator at the left of the location field
    LoadProgressView* m_progress { nullptr };      // indeterminate load line under the toolbar
    SuggestionWindow* m_suggestions { nullptr };   // omnibox dropdown (own looper); created lazily
    u64 m_omni_token { 0 };                        // bumped on each keystroke; echoed by autocomplete results
    Vector<ByteString> m_suggestion_nav;           // the navigate text for each visible suggestion row
    BCardLayout* m_pages { nullptr };
    BView* m_chrome { nullptr };   // tab strip + toolbar; hidden as a unit while a page is fullscreen
    FindBar* m_find_bar { nullptr }; // find-in-page strip below the toolbar; hidden unless a find is active
    bool m_fullscreen { false };
    BRect m_restore_frame;                              // window frame saved on enter, restored on exit
    window_look m_restore_look { B_DOCUMENT_WINDOW_LOOK }; // decorator saved on enter, restored on exit

    HashMap<u64, BMessenger> m_open_dialogs; // dialog id -> its panel

    // The one <input type=file> picker this window has open. A picker needs a user gesture, so only the focused
    // tab can raise one; the window keeps a single pending slot and resolves it on the Core thread. It owns the
    // ref filter (the panel does not) and deletes both in clear_file_picker().
    BFilePanel* m_file_picker { nullptr };
    BRefFilter* m_file_picker_filter { nullptr };
    bool m_file_picker_pending { false };
    u64 m_file_picker_tab { 0 };
    u64 m_file_picker_id { 0 };

    HashMap<u64, BMessenger> m_open_color_pickers; // color picker id -> its panel

    // The one JavaScript console for this window (issue #7). Created on first Command+Option+J and kept for the
    // window's life (closing it only hides it); torn down in the destructor. Shows the active tab's output only.
    ConsoleWindow* m_console_window { nullptr };

    bool m_may_quit { false };

    BookmarksBar* m_bookmarks_bar { nullptr };
    AK::Vector<BookmarkEntry> m_bookmarks;
    BMessenger m_bookmarks_manager;
    bool m_bookmarks_manager_open { false };
    bool m_bookmarks_bar_visible { false };
};

}

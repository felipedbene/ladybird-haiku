/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <LibWebView/Application.h>
#include <LibURL/InternalURLs.h>
#include <LibWebView/Options.h>
#include <LibWebCommon/Page/ViewportIsFullscreen.h>
#include <UI/Haiku/Application.h>
#include <UI/Haiku/BrowserWindow.h>
#include <UI/Haiku/Bookmarks.h>
#include <UI/Haiku/BookmarksBar.h>
#include <UI/Haiku/BookmarksWindow.h>
#include <UI/Haiku/ConsoleWindow.h>
#include <UI/Haiku/CrashOverlay.h>
#include <UI/Haiku/DevToolsMessages.h>
#include <UI/Haiku/Dialogs.h>
#include <UI/Haiku/FindBar.h>
#include <UI/Haiku/LoadProgressView.h>
#include <UI/Haiku/Messages.h>
#include <UI/Haiku/PageView.h>
#include <UI/Haiku/PrintSupport.h>
#include <UI/Haiku/SecurityButton.h>
#include <UI/Haiku/SuggestionWindow.h>
#include <UI/Haiku/ProfilePrompt.h>
#include <UI/Haiku/Tab.h>
#include <UI/Haiku/TabStrip.h>
#include <UI/Haiku/WindowModel.h>

#include <AK/ByteString.h>
#include <AK/Vector.h>

#include <Alert.h>
#include <AppDefs.h>
#include <Application.h>
#include <Bitmap.h>
#include <Button.h>
#include <CardLayout.h>
#include <Entry.h>
#include <FilePanel.h>
#include <Font.h>
#include <Path.h>
#include <GroupView.h>
#include <LayoutBuilder.h>
#include <MenuItem.h>
#include <Menu.h>
#include <MenuBar.h>
#include <MenuItem.h>
#include <MessageFilter.h>
#include <MessageRunner.h>
#include <PopUpMenu.h>
#include <Screen.h>
#include <String.h>
#include <StringView.h>
#include <TextControl.h>
#include <TextView.h>
#include <TypeConstants.h>

namespace Ladybird {

namespace {

// [W] Core thread -> this window: a print request's full-document screenshot is ready at "path" (a PNG).
// File-private; the 'J' namespace byte is this track's (issue #7 printing).
constexpr uint32 kMsgPrintReady = four_cc('l', 'b', 'J', 'p');

// BTextControl's own Enter handling is unusable for a location field (src/kits/interface/TextInput.cpp): Enter
// does nothing if the text is unchanged since focus (:99-103), and losing focus with edited text Invokes (:133-134),
// which would navigate to half-typed text when the user clicks the page. So the control has no message, and this
// filter on its text view takes Enter and Escape.
class LocationKeyFilter final : public BMessageFilter {
public:
    LocationKeyFilter(BLooper* window, BTextView* text_view)
        : BMessageFilter(B_ANY_DELIVERY, B_ANY_SOURCE, B_KEY_DOWN)
        , m_window(window)
        , m_text_view(text_view)
    {
    }

    virtual filter_result Filter(BMessage* message, BHandler**) override
    {
        char const* bytes = nullptr;
        if (message->FindString("bytes", &bytes) != B_OK || !bytes || bytes[0] == '\0' || bytes[1] != '\0')
            return B_DISPATCH_MESSAGE;
        if (bytes[0] == B_ENTER) {
            BMessage navigate(kMsgNavigate);
            navigate.AddString("text", m_text_view->Text());
            m_window->PostMessage(&navigate);
            return B_SKIP_MESSAGE;
        }
        if (bytes[0] == B_ESCAPE) {
            m_window->PostMessage(kMsgOmniDismiss); // close the suggestion dropdown, else restore the URL
            return B_SKIP_MESSAGE;
        }
        if (bytes[0] == B_UP_ARROW || bytes[0] == B_DOWN_ARROW) {
            BMessage step(kMsgOmniStep);
            step.AddInt32("dir", bytes[0] == B_DOWN_ARROW ? 1 : -1);
            m_window->PostMessage(&step);
            return B_SKIP_MESSAGE;
        }
        return B_DISPATCH_MESSAGE;
    }

private:
    BLooper* m_window { nullptr };
    BTextView* m_text_view { nullptr };
};

// Private window->window reply so a zoom change on the Core thread updates the toolbar indicator. Track 'M'.
constexpr uint32 kMsgZoomChanged = four_cc('l', 'b', 'M', 'z');

// The Back and Forward toolbar buttons. A plain primary click navigates exactly as a BButton would (its own
// BMessage -- kMsgBack/kMsgForward -- reaches the window). A right-click, or a primary press held past the
// long-press delay, instead asks the window to drop a BPopUpMenu of that direction's session history
// (kMsgNavMenuRequest). The button keeps no engine state: the window round-trips the request to the Core thread
// and places the returned menu. MouseDown/Up are handled here rather than letting BButton track, so a long-press
// can pre-empt the click without a second navigation firing.
class NavButton final : public BButton {
public:
    NavButton(char const* name, char const* label, BMessage* click_message, int direction)
        : BButton(name, label, click_message)
        , m_direction(direction)
    {
    }

    virtual ~NavButton() override { delete m_longpress; }

    virtual void MouseDown(BPoint) override
    {
        int32 buttons = 0;
        if (auto* current = Window() != nullptr ? Window()->CurrentMessage() : nullptr)
            current->FindInt32("buttons", &buttons);

        if ((buttons & B_SECONDARY_MOUSE_BUTTON) != 0) {
            request_menu(); // right-click opens the menu and never navigates
            return;
        }

        if (!IsEnabled())
            return;

        m_pressed = true;
        m_menu_shown = false;
        SetValue(B_CONTROL_ON);
        SetMouseEventMask(B_POINTER_EVENTS, B_LOCK_WINDOW_FOCUS);

        delete m_longpress;
        BMessage fire(kMsgNavLongPress);
        m_longpress = new BMessageRunner(BMessenger(this), &fire, kLongPressDelay, 1);
    }

    virtual void MouseUp(BPoint where) override
    {
        delete m_longpress;
        m_longpress = nullptr;
        if (!m_pressed)
            return;
        m_pressed = false;
        SetValue(B_CONTROL_OFF);
        if (m_menu_shown)
            return; // the long-press already opened the menu; do not also navigate
        if (Bounds().Contains(where))
            Invoke(); // short click inside the button: navigate, as a plain BButton would
    }

    virtual void MessageReceived(BMessage* message) override
    {
        if (message->what == kMsgNavLongPress) {
            delete m_longpress;
            m_longpress = nullptr;
            if (m_pressed && !m_menu_shown) {
                m_menu_shown = true;
                SetValue(B_CONTROL_OFF);
                request_menu();
            }
            return;
        }
        BButton::MessageReceived(message);
    }

private:
    static constexpr bigtime_t kLongPressDelay = 450000; // 0.45 s

    void request_menu()
    {
        if (Window() == nullptr)
            return;
        BMessage request(kMsgNavMenuRequest);
        request.AddInt32("direction", m_direction);
        BPoint screen = ConvertToScreen(BPoint(0, Bounds().Height() + 2));
        request.AddFloat("x", screen.x);
        request.AddFloat("y", screen.y);
        Window()->PostMessage(&request);
    }

    int m_direction { -1 };
    bool m_pressed { false };
    bool m_menu_shown { false };
    BMessageRunner* m_longpress { nullptr };
};

}

BrowserWindow::BrowserWindow(BRect frame, u64 model_id, bool is_private)
    : BWindow(frame, is_private ? "Ladybird (Private)" : "Ladybird", B_DOCUMENT_WINDOW_LOOK, B_NORMAL_WINDOW_FEEL, B_AUTO_UPDATE_SIZE_LIMITS | B_ASYNCHRONOUS_CONTROLS)
    , m_model_id(model_id)
    , m_is_private(is_private)
{
    // Drop BWindow's built-in Command+W -> B_QUIT_REQUESTED before the menu bar attaches, so the File menu's
    // "Close Tab" item can bind Command+W to closing the current tab (menu items register with the window on attach).
    RemoveShortcut('W', B_COMMAND_KEY);

    m_tab_strip = new TabStrip();
    // Text labels, not icons: a generic, font-only toolbar that renders on any DeBeOS image. Words rather than
    // U+25C0/U+25B6, which Noto Sans (the default UI font) does not contain.
    m_back_button = new NavButton("back", "Back", new BMessage(kMsgBack), -1);
    m_forward_button = new NavButton("forward", "Forward", new BMessage(kMsgForward), +1);
    m_reload_button = new BButton("reload", "Reload", new BMessage(kMsgReloadOrStop));
    // Keyboard navigation cycles between the page and the location field only, as in every mainstream browser:
    // Tab out of the page reaches the URL. Left navigable, Tab from the page landed on the Back button (measured:
    // Tab, typed URL, Enter -- and Enter pressed Back). Each button has a shortcut instead (Command+[Shift+]Left/
    // Right, Command+R, Command+T). Cleared before SetEnabled(), which only restores B_NAVIGABLE when it removed it
    // (src/kits/interface/Control.cpp:351-364).
    for (auto* button : { m_back_button, m_forward_button, m_reload_button })
        button->SetFlags(button->Flags() & ~B_NAVIGABLE);
    m_back_button->SetEnabled(false);
    m_forward_button->SetEnabled(false);
    for (auto* button : { m_back_button, m_forward_button })
        button->SetExplicitMaxSize(BSize(button->PreferredSize().width, B_SIZE_UNSET));

    m_location = new BTextControl("location", nullptr, "", nullptr);
    m_location->SetMessage(nullptr);
    m_location->SetModificationMessage(new BMessage(kMsgLocationEdited));
    m_location->TextView()->AddFilter(new LocationKeyFilter(this, m_location->TextView()));

    // Zoom percentage, shown in the toolbar only while the page is not at 100%.
    m_zoom_indicator = new BStringView("zoom", "");
    m_zoom_indicator->SetToolTip("Page zoom");
    m_zoom_indicator->Hide();

    build_menu_bar();

    m_bookmarks_bar = new BookmarksBar();

    // Security indicator at the left of the location field (issue #7): reflects the page's URL scheme and opens
    // the site-info panel when clicked.
    m_security_button = new SecurityButton(new BMessage(kMsgCmdSiteInfo));
    m_security_button->SetExplicitMinSize(BSize(22, 22));
    m_security_button->SetExplicitMaxSize(BSize(22, 22));

    // Indeterminate load-progress line under the toolbar (issue #7).
    m_progress = new LoadProgressView();

    m_pages = new BCardLayout();
    auto* pages_view = new BView("pages", 0, m_pages);

    // The tab strip and the toolbar together are the chrome. Wrapping them in one view lets the Fullscreen API
    // hide the whole bar as a unit (enter_fullscreen()) so the page fills the window, and show it again on exit.
    m_chrome = new BView("chrome", 0);
    auto chrome_layout = BLayoutBuilder::Group<>(m_chrome, B_VERTICAL, 0);
    chrome_layout.Add(m_menu_bar);
    chrome_layout.Add(m_tab_strip);
    auto toolbar = chrome_layout.AddGroup(B_HORIZONTAL, B_USE_SMALL_SPACING);
    toolbar.SetInsets(B_USE_SMALL_SPACING, B_USE_SMALL_SPACING, B_USE_SMALL_SPACING, B_USE_SMALL_SPACING);
    // A private window carries a clear, font-safe marker at the head of the toolbar (in addition to the window
    // title), coloured to stand apart from the chrome.
    if (m_is_private) {
        auto* badge = new BStringView("private_badge", "Private");
        BFont badge_font(be_bold_font);
        badge->SetFont(&badge_font);
        rgb_color private_accent = { 150, 36, 170, 255 }; // purple, the conventional private-browsing accent
        badge->SetHighColor(private_accent);
        badge->SetExplicitMaxSize(BSize(badge->PreferredSize().width, B_SIZE_UNSET));
        toolbar.Add(badge);
    }
    toolbar.Add(m_back_button)
        .Add(m_forward_button)
        .Add(m_reload_button)
        .Add(m_security_button)
        .Add(m_location, 10.0f)
        .Add(m_zoom_indicator)
        .End()
        .Add(m_progress)
        .Add(m_bookmarks_bar);

    m_find_bar = new FindBar();

    BLayoutBuilder::Group<>(this, B_VERTICAL, 0)
        .Add(m_chrome)
        .Add(m_find_bar)
        .Add(pages_view, 1.0f);

    m_find_bar->Hide(); // shown on Command+F (kMsgCmdFindInPage)

    // The menu bar is the window's keyboard menu, and every browser command is a BMenuItem that registers its own
    // Command-key shortcut with the window (build_menu_bar). The one shortcut a menu item cannot express is kept
    // here: Command+= is an alias for the View menu's "Zoom In" (Command++), which needs Shift on most layouts.
    SetKeyMenuBar(m_menu_bar);
    AddShortcut('=', B_COMMAND_KEY, new BMessage(kMsgCmdZoomIn));

    m_bookmarks_bar->Hide();
    request_bookmarks();
}

void BrowserWindow::build_menu_bar()
{
    m_menu_bar = new BMenuBar("menu bar");

    auto add = [](BMenu* menu, char const* label, uint32 what, char shortcut = 0, uint32 modifiers = 0) {
        menu->AddItem(new BMenuItem(label, new BMessage(what), shortcut, modifiers));
    };

    auto* file_menu = new BMenu("File");
    add(file_menu, "New Tab", kMsgNewTab, 'T');
    add(file_menu, "New Window", kMsgCmdNewWindow, 'N');
    add(file_menu, "New Private Window", kMsgCmdNewPrivateWindow, 'N', B_SHIFT_KEY);
    add(file_menu, "New Window in Profile…", kMsgShowProfilePrompt, 'M', B_SHIFT_KEY);
    file_menu->AddSeparatorItem();
    add(file_menu, "Open Location", kMsgFocusLocation, 'L');
    file_menu->AddSeparatorItem();
    add(file_menu, "Close Tab", kMsgCloseCurrentTab, 'W');
    file_menu->AddSeparatorItem();
    add(file_menu, "Print" B_UTF8_ELLIPSIS, kMsgCmdPrint, 'P');
    file_menu->AddSeparatorItem();
    auto* quit_item = new BMenuItem("Quit", new BMessage(B_QUIT_REQUESTED), 'Q');
    quit_item->SetTarget(be_app);
    file_menu->AddItem(quit_item);
    m_menu_bar->AddItem(file_menu);

    auto* edit_menu = new BMenu("Edit");
    add(edit_menu, "Cut", B_CUT, 'X');
    add(edit_menu, "Copy", B_COPY, 'C');
    add(edit_menu, "Paste", B_PASTE, 'V');
    add(edit_menu, "Select All", B_SELECT_ALL, 'A');
    edit_menu->AddSeparatorItem();
    add(edit_menu, "Find in Page" B_UTF8_ELLIPSIS, kMsgCmdFindInPage, 'F');
    add(edit_menu, "Find Next", kMsgCmdFindNext, 'G');
    add(edit_menu, "Find Previous", kMsgCmdFindPrevious, 'G', B_SHIFT_KEY);
    edit_menu->AddSeparatorItem();
    add(edit_menu, "Settings" B_UTF8_ELLIPSIS, kMsgCmdShowSettings, ',');
    m_menu_bar->AddItem(edit_menu);

    auto* view_menu = new BMenu("View");
    add(view_menu, "Zoom In", kMsgCmdZoomIn, '+');
    add(view_menu, "Zoom Out", kMsgCmdZoomOut, '-');
    add(view_menu, "Reset Zoom", kMsgCmdZoomReset, '0');
    view_menu->AddSeparatorItem();
    add(view_menu, "View Source", kMsgCmdViewSource, 'U');
    add(view_menu, "Developer Tools", kMsgCmdToggleDevTools, 'I', B_OPTION_KEY);
    add(view_menu, "JavaScript Console", kMsgCmdShowConsole, 'J', B_OPTION_KEY);
    view_menu->AddSeparatorItem();
    add(view_menu, "Downloads", kMsgCmdShowDownloads, 'J');
    m_menu_bar->AddItem(view_menu);

    auto* history_menu = new BMenu("History");
    add(history_menu, "Show All History", kMsgCmdShowHistory, 'Y');
    add(history_menu, "Reopen Closed Tab", kMsgCmdReopenClosedTab, 'T', B_SHIFT_KEY);
    m_menu_bar->AddItem(history_menu);

    auto* bookmarks_menu = new BMenu("Bookmarks");
    add(bookmarks_menu, "Add Bookmark", kMsgCmdAddBookmark, 'D');
    add(bookmarks_menu, "Show Bookmarks", kMsgCmdShowBookmarks);
    add(bookmarks_menu, "Show Bookmarks Bar", kMsgCmdToggleBookmarksBar, 'B', B_SHIFT_KEY);
    m_menu_bar->AddItem(bookmarks_menu);

    auto* go_menu = new BMenu("Go");
    add(go_menu, "Back", kMsgBack, B_LEFT_ARROW, B_SHIFT_KEY);
    add(go_menu, "Forward", kMsgForward, B_RIGHT_ARROW, B_SHIFT_KEY);
    add(go_menu, "Reload", kMsgReloadOrStop, 'R');
    go_menu->AddSeparatorItem();
    add(go_menu, "Site Information", kMsgCmdSiteInfo);
    m_menu_bar->AddItem(go_menu);

    auto* help_menu = new BMenu("Help");
    add(help_menu, "About Ladybird", kMsgCmdAbout);
    m_menu_bar->AddItem(help_menu);
}

void BrowserWindow::open_new_window()
{
    Application::post_to_core([] {
        Application::the().new_window({ WebView::Application::settings().new_tab_page_url() });
    });
}

void BrowserWindow::show_about_box()
{
    auto* alert = new BAlert("About Ladybird",
        "Ladybird\n\nAn independent web browser.\nNative Haiku (DeBeOS) front end.",
        "OK", nullptr, nullptr, B_WIDTH_AS_USUAL, B_INFO_ALERT);
    alert->SetShortcut(0, B_ESCAPE);
    alert->Go(nullptr); // asynchronous: the alert runs its own looper and deletes itself
}

// Cut/Copy/Paste/Select All act on whatever has key focus. The location field (a BTextView) handles the Interface
// Kit's standard edit messages itself; when the page has focus the edit action is applied to the web content
// through the engine, on the Core thread.
void BrowserWindow::route_edit_command(uint32 command)
{
    if (auto* text_view = dynamic_cast<BTextView*>(CurrentFocus())) {
        BMessage edit(command);
        PostMessage(&edit, text_view);
        return;
    }
    post_to_current_tab([command](Tab& tab) {
        switch (command) {
        case B_SELECT_ALL:
            tab.view().select_all();
            break;
        case B_PASTE:
            tab.view().paste_from_clipboard();
            break;
        case B_COPY:
            tab.view().selected_text()->when_resolved([](auto& text) {
                if (text.is_empty())
                    return;
                if (auto string = String::from_utf8(StringView { text.characters(), text.length() }); !string.is_error())
                    WebView::Application::the().set_clipboard_text(string.release_value());
            });
            break;
        case B_CUT:
            tab.view().cut_selected_text()->when_resolved([](auto& text) {
                if (text.is_empty())
                    return;
                if (auto string = String::from_utf8(StringView { text.characters(), text.length() }); !string.is_error())
                    WebView::Application::the().set_clipboard_text(string.release_value());
            });
            break;
        default:
            break;
        }
    });
}

// Zoom is engine state (ViewImplementation::m_zoom_level), applied on the Core thread. After changing it the new
// level is read back and posted to this window so the toolbar indicator and the tab's stored zoom stay in step.
void BrowserWindow::adjust_zoom(ZoomAction action)
{
    if (!m_current_tab_id.has_value())
        return;
    auto tab_id = *m_current_tab_id;
    BMessenger self(this);
    post_to_tab(tab_id, [action, tab_id, self](Tab& tab) {
        switch (action) {
        case ZoomAction::In:
            tab.view().zoom_in();
            break;
        case ZoomAction::Out:
            tab.view().zoom_out();
            break;
        case ZoomAction::Reset:
            tab.view().reset_zoom();
            break;
        }
        BMessage update(kMsgZoomChanged);
        update.AddUInt64("tab", tab_id);
        update.AddDouble("zoom", tab.view().zoom_level());
        self.SendMessage(&update);
    });
}

void BrowserWindow::update_zoom_indicator(double zoom_level)
{
    if (m_zoom_indicator == nullptr)
        return;
    int percent = static_cast<int>(zoom_level * 100.0 + 0.5);
    if (percent == 100) {
        m_zoom_indicator->SetText("");
        if (!m_zoom_indicator->IsHidden(m_zoom_indicator))
            m_zoom_indicator->Hide();
        return;
    }
    BString label;
    label << percent << "%";
    m_zoom_indicator->SetText(label.String());
    if (m_zoom_indicator->IsHidden(m_zoom_indicator))
        m_zoom_indicator->Show();
}

BrowserWindow::~BrowserWindow()
{
    clear_file_picker();
    // The console window is hidden, never quit, on a user close; destroy it for real with the window that owns it.
    if (m_console_window != nullptr && m_console_window->Lock())
        m_console_window->Quit(); // Quit() deletes the window and releases the lock
    m_console_window = nullptr;
    if (m_suggestions != nullptr) {
        if (m_suggestions->LockLooper())
            m_suggestions->Quit();
    }
}

void BrowserWindow::clear_file_picker()
{
    delete m_file_picker; // deletes the panel, its window, and the OK BMessage it adopted
    m_file_picker = nullptr;
    delete m_file_picker_filter; // the panel does not own its ref filter
    m_file_picker_filter = nullptr;
    m_file_picker_pending = false;
}

void BrowserWindow::post_to_model(Function<void(WindowModel&)> task)
{
    Application::post_to_core([model_id = m_model_id, task = move(task)]() mutable {
        if (auto* model = Application::the().window_model(model_id))
            task(*model);
    });
}

void BrowserWindow::post_to_tab(u64 tab_id, Function<void(Tab&)> task)
{
    post_to_model([tab_id, task = move(task)](WindowModel& model) mutable {
        if (auto* tab = model.tab(tab_id))
            task(*tab);
    });
}

void BrowserWindow::post_to_current_tab(Function<void(Tab&)> task)
{
    if (m_current_tab_id.has_value())
        post_to_tab(*m_current_tab_id, move(task));
}

void BrowserWindow::start_print_current_tab()
{
    if (!m_current_tab_id.has_value())
        return;

    // The screenshot API lives on the engine's Core thread; capture a full-document PNG there, then hand its
    // path back to this window, where the Print Kit panels and BPrintJob must run.
    BMessenger messenger(this);
    post_to_current_tab([messenger](Tab& tab) mutable {
        tab.view().take_screenshot(WebView::ViewImplementation::ScreenshotType::Full)
            ->when_resolved([messenger](LexicalPath const& path) mutable {
                BMessage message(kMsgPrintReady);
                message.AddString("path", path.string().characters());
                messenger.SendMessage(&message);
            })
            .when_rejected([](auto const&) {
                // A screenshot is already in progress, or the engine could not paint; nothing to print.
            });
    });
}

void BrowserWindow::add_tab(BMessage const& message)
{
    uint64 tab_id = 0;
    uint64 view_id = 0;
    void* surface_pointer = nullptr;
    if (message.FindUInt64("tab", &tab_id) != B_OK || message.FindUInt64("view", &view_id) != B_OK
        || message.FindPointer("surface", &surface_pointer) != B_OK || !surface_pointer)
        return;
    // WindowModel::create_new_tab took one reference for this message; adopt it.
    auto surface = adopt_ref(*static_cast<PresentSurface*>(surface_pointer));
    auto* page_view = new PageView(tab_id, view_id, move(surface));
    m_pages->AddView(page_view);
    m_tab_strip->add_tab(tab_id);
    TabState state;
    state.page_view = page_view;
    m_tabs.set(tab_id, move(state));
}

void BrowserWindow::remove_tab(u64 tab_id)
{
    auto state = m_tabs.take(tab_id);
    if (!state.has_value())
        return;
    if (!state->url.is_empty()) {
        m_closed_tabs.append(state->url);
        if (m_closed_tabs.size() > 25)
            m_closed_tabs.remove(0);
    }
    m_tab_strip->remove_tab(tab_id);
    m_pages->RemoveView(state->page_view);
    state->page_view->RemoveSelf();
    delete state->page_view; // the window owns its PageViews; the engine side is already gone or going
    if (m_current_tab_id == tab_id)
        m_current_tab_id = {};
}

void BrowserWindow::activate_tab(u64 tab_id, bool activate_window)
{
    auto it = m_tabs.find(tab_id);
    if (it == m_tabs.end())
        return;
    m_current_tab_id = tab_id;
    close_suggestions();
    m_tab_strip->select(tab_id);
    if (auto index = m_pages->IndexOfView(it->value.page_view); index >= 0)
        m_pages->SetVisibleItem(index);
    bool location_focused = m_location->TextView()->IsFocus();
    if (!location_focused)
        it->value.page_view->MakeFocus(true);
    apply_current_tab_state();
    // Switching tabs abandons whatever was being typed for the previous one, so the field shows this tab's URL even
    // while it keeps focus (apply_current_tab_state() leaves a focused field alone; measured: a tab opened from a
    // second launch otherwise kept the previous tab's "about:newtab").
    if (location_focused) {
        m_location->SetText(it->value.url.characters());
        m_last_location_text = m_location->Text();
        m_location->TextView()->SelectAll();
    }
    if (activate_window)
        Activate(true);
    apply_find_state_to_bar();
    // The console shows one tab at a time; switching tabs clears it and retitles it for the now-current tab.
    reset_console_to_current_tab();
}

void BrowserWindow::set_location_text(ByteString const& url)
{
    // Never overwrite what the user is typing: a focused field is replaced only while it still holds exactly what
    // this window last put there (so a URL that arrives after Command+T or a tab switch still shows up).
    if (m_location->TextView()->IsFocus() && m_last_location_text != m_location->Text())
        return;
    bool select = m_location->TextView()->IsFocus();
    m_location->SetText(url.characters());
    m_last_location_text = m_location->Text();
    if (select)
        m_location->TextView()->SelectAll();
}

void BrowserWindow::apply_theme_color(TabState const& state)
{
    // Tint the tab strip with the page's theme-color, or clear back to the system colour when the page has none.
    if (state.has_theme_color)
        m_tab_strip->set_theme_color(state.theme_color);
    else
        m_tab_strip->set_theme_color({});
}

void BrowserWindow::apply_current_tab_state()
{
    if (!m_current_tab_id.has_value())
        return;
    auto it = m_tabs.find(*m_current_tab_id);
    if (it == m_tabs.end())
        return;
    auto const& state = it->value;
    BString title;
    if (state.title.is_empty())
        title = "Ladybird";
    else
        title << state.title.characters() << " - Ladybird"; // the Qt chrome's format (UI/Qt/BrowserWindow.cpp:938-944)
    if (m_is_private)
        title << " (Private)"; // keep the private marker in the title after a page sets its own title
    SetTitle(title.String());
    set_location_text(state.url);
    m_back_button->SetEnabled(state.can_go_back);
    m_forward_button->SetEnabled(state.can_go_forward);
    m_reload_button->SetLabel(state.loading ? "Stop" : "Reload");
    update_zoom_indicator(state.zoom_level);
    if (m_progress != nullptr)
        m_progress->set_loading(state.loading);
    update_security_indicator();
    apply_theme_color(state);
}

void BrowserWindow::focus_and_restore_location()
{
    if (m_current_tab_id.has_value()) {
        if (auto it = m_tabs.find(*m_current_tab_id); it != m_tabs.end()) {
            m_location->SetText(it->value.url.characters());
            m_last_location_text = m_location->Text();
        }
    }
    close_suggestions();
    m_location->MakeFocus(true);
    m_location->TextView()->SelectAll();
    update_security_indicator();
}

void BrowserWindow::update_security_indicator()
{
    if (m_security_button == nullptr)
        return;
    ByteString url;
    if (m_current_tab_id.has_value()) {
        if (auto it = m_tabs.find(*m_current_tab_id); it != m_tabs.end())
            url = it->value.url;
    }
    m_security_button->set_scheme(security_scheme_for_url(url));
}

void BrowserWindow::open_site_info()
{
    if (m_security_button == nullptr)
        return;
    ByteString url;
    if (m_current_tab_id.has_value()) {
        if (auto it = m_tabs.find(*m_current_tab_id); it != m_tabs.end())
            url = it->value.url;
    }

    char const* connection = "Connection: unknown scheme";
    switch (security_scheme_for_url(url)) {
    case SecurityScheme::Https:
        connection = "Connection: secure (HTTPS, encrypted)";
        break;
    case SecurityScheme::Http:
        connection = "Connection: not secure (HTTP, cleartext)";
        break;
    case SecurityScheme::File:
        connection = "Local file on this computer";
        break;
    case SecurityScheme::About:
        connection = "Ladybird internal page";
        break;
    case SecurityScheme::Other:
        connection = "Connection: unknown scheme";
        break;
    }

    auto* menu = new BPopUpMenu("site info", false, false);
    auto add_info = [menu](BString const& text) {
        auto* item = new BMenuItem(text.String(), nullptr);
        item->SetEnabled(false);
        menu->AddItem(item);
    };

    add_info("Site information");
    menu->AddSeparatorItem();
    BString address("Address: ");
    address << (url.is_empty() ? "(none)" : url.characters());
    add_info(address);
    add_info(connection);
    // LibWebView does not surface the server certificate to the chrome at this revision, so no certificate detail
    // is shown. Permission state is reported generically.
    add_info("Location access: ask on request");

    BPoint where = m_security_button->ConvertToScreen(BPoint(0, m_security_button->Bounds().Height() + 2));
    menu->Go(where, true, false, false);
    delete menu;
}

void BrowserWindow::location_text_edited()
{
    update_security_indicator();
    if (!m_location->TextView()->IsFocus()) {
        close_suggestions();
        return;
    }
    ByteString text = m_location->Text();
    auto input = String::from_utf8(StringView { text.characters(), text.length() });
    if (input.is_error())
        return;
    auto token = ++m_omni_token;
    post_to_current_tab([token, query = input.release_value()](Tab& tab) { tab.query_autocomplete(token, query); });
}

void BrowserWindow::show_suggestions(BMessage const& message)
{
    auto token = message.GetUInt64("token", 0);
    if (token != m_omni_token)
        return; // a result for text the user has already moved past
    if (!m_location->TextView()->IsFocus()) {
        close_suggestions();
        return;
    }

    m_suggestion_nav.clear();
    Vector<BString> displays;
    Vector<BString> subtitles;
    char const* nav = nullptr;
    for (int32 i = 0; message.FindString("nav", i, &nav) == B_OK; ++i) {
        m_suggestion_nav.append(ByteString { nav });
        displays.append(BString { message.GetString("disp", i, nav) });
        subtitles.append(BString { message.GetString("sub", i, "") });
    }

    if (m_suggestion_nav.is_empty()) {
        close_suggestions();
        return;
    }

    if (m_suggestions == nullptr)
        m_suggestions = new SuggestionWindow(BMessenger(this));

    BRect field = m_location->ConvertToScreen(m_location->Bounds());
    m_suggestions->update(displays, subtitles, field);
}

void BrowserWindow::move_suggestion_selection(int direction)
{
    if (m_suggestions != nullptr && m_suggestions->is_showing())
        m_suggestions->move_selection(direction);
}

void BrowserWindow::choose_suggestion(int row)
{
    if (row < 0 || static_cast<size_t>(row) >= m_suggestion_nav.size())
        return;
    auto nav = m_suggestion_nav[row];
    close_suggestions();
    auto input = String::from_utf8(StringView { nav.characters(), nav.length() });
    if (input.is_error() || input.value().is_empty())
        return;
    if (m_current_tab_id.has_value()) {
        if (auto it = m_tabs.find(*m_current_tab_id); it != m_tabs.end())
            it->value.page_view->MakeFocus(true);
    }
    post_to_current_tab([input = input.release_value()](Tab& tab) {
        tab.cancel_autocomplete();
        tab.navigate_from_user_input(input);
    });
}

void BrowserWindow::close_suggestions()
{
    m_suggestion_nav.clear();
    if (m_suggestions != nullptr)
        m_suggestions->close_panel();
}

// Open the small modal that asks for a profile name. On OK it posts kMsgNewProfileWindow back here, which the
// Core thread turns into a separate Ladybird process bound to that profile (Application::launch_profile_window).
void BrowserWindow::open_profile_prompt()
{
    auto* prompt = new ProfilePrompt(BMessenger(this));
    prompt->CenterIn(Frame());
    prompt->Show();
}

// Build and run the native <select> menu for a tab's page. It opens at the control -- screen coordinates derived
// from that tab's PageView -- and blocks this window thread while the user chooses, as a modal menu should; the
// chosen option id, or none on cancel/dismiss, is posted back to the Core thread. The engine holds the element
// open until that reply, so every exit path reports exactly once.
void BrowserWindow::show_select_dropdown(u64 tab_id, BMessage const& request)
{
    auto it = m_tabs.find(tab_id);
    if (it == m_tabs.end()) {
        post_to_tab(tab_id, [](Tab& tab) { tab.select_dropdown_closed({}); });
        return;
    }

    auto* menu = new BPopUpMenu("select", false, false);
    int32 count = request.GetInt32("count", 0);
    for (int32 i = 0; i < count; ++i) {
        int32 kind = request.GetInt32("kind", i, 0);
        if (kind == 3) {
            menu->AddSeparatorItem();
            continue;
        }
        char const* raw_label = nullptr;
        if (request.FindString("label", i, &raw_label) != B_OK || raw_label == nullptr)
            raw_label = "";
        BString label;
        if (kind == 1)
            label << "    "; // indent a grouped option under its heading
        label << raw_label;

        auto* item_message = new BMessage(kMsgShowSelectDropdown);
        item_message->AddInt32("opt_id", request.GetInt32("opt_id", i, -1));
        auto* item = new BMenuItem(label.String(), item_message);
        item->SetMarked(request.GetBool("selected", i, false));
        if (kind == 2 || request.GetBool("disabled", i, false))
            item->SetEnabled(false);
        menu->AddItem(item);
    }

    BPoint where = it->value.page_view->ConvertToScreen(
        BPoint(request.GetInt32("x", 0), request.GetInt32("y", 0)));
    BMenuItem* chosen = menu->Go(where, false, true);

    Optional<u32> selected_id;
    if (chosen != nullptr && chosen->Message() != nullptr) {
        int32 opt_id = chosen->Message()->GetInt32("opt_id", -1);
        if (opt_id >= 0)
            selected_id = static_cast<u32>(opt_id);
    }
    delete menu;

    post_to_tab(tab_id, [selected_id](Tab& tab) { tab.select_dropdown_closed(selected_id); });
}

void BrowserWindow::show_context_menu(BMessage const& message)
{
    uint64 tab_id = 0;
    if (message.FindUInt64("tab", &tab_id) != B_OK)
        return;
    auto it = m_tabs.find(tab_id);
    if (it == m_tabs.end())
        return;

    auto kind = static_cast<ContextMenuKind>(message.GetInt32("kind", 0));
    BMessage menu_message;
    if (message.FindMessage("menu", &menu_message) != B_OK)
        return;

    auto* popup = new BPopUpMenu("context menu", false, false);
    populate_context_menu(popup, menu_message);
    if (popup->CountItems() == 0) {
        delete popup;
        return;
    }

    // The engine hands over a widget-space click position (device pixels, ratio 1 on Haiku); convert it to screen
    // coordinates through the requesting tab's view.
    BPoint where = it->value.page_view->ConvertToScreen(BPoint(message.GetInt32("x", 0), message.GetInt32("y", 0)));
    BMenuItem* chosen = popup->Go(where, false, true, false);
    if (chosen != nullptr) {
        if (auto const* chosen_message = chosen->Message(); chosen_message != nullptr) {
            auto index = chosen_message->GetInt32("index", -1);
            if (index >= 0)
                post_to_tab(tab_id, [kind, index](Tab& tab) { tab.activate_context_menu_action(kind, index); });
        }
    }
    delete popup;
}

// Drop a BPopUpMenu of the session history a NavButton asked for. The Core thread built the item list
// (Tab::request_history_menu) and the direction/point travel with it; a chosen item traverses that tab to the
// item's step. An empty list (nothing in that direction) shows nothing.
void BrowserWindow::show_history_menu(BMessage const& message)
{
    auto* popup = new BPopUpMenu("history", false, false);
    BMessage item;
    for (int32 i = 0; message.FindMessage("item", i, &item) == B_OK; ++i) {
        auto const* label = item.GetString("label", "");
        auto* item_message = new BMessage(kMsgHistoryMenuPick);
        item_message->AddInt32("step", item.GetInt32("step", 0));
        popup->AddItem(new BMenuItem(label, item_message));
    }
    if (popup->CountItems() == 0) {
        delete popup;
        return;
    }

    BPoint where(message.GetFloat("x", 0), message.GetFloat("y", 0));
    BMenuItem* chosen = popup->Go(where, false, true, false);
    if (chosen != nullptr) {
        if (auto const* chosen_message = chosen->Message(); chosen_message != nullptr) {
            auto step = chosen_message->GetInt32("step", 0);
            post_to_current_tab([step](Tab& tab) { tab.traverse_history_to_step(step); });
        }
    }
    delete popup;
}

namespace {
// Per-tab context-menu actions (issue #7). Item messages carry this under "action".
enum TabMenuAction {
    TabReload = 1,
    TabDuplicate,
    TabTogglePin,
    TabClose,
    TabCloseOthers,
    TabCloseToRight,
    TabMoveToNewWindow,
    TabNewGroup,
    TabToggleCollapse,
    TabUngroup,
};
}

// The per-tab context menu, raised by a right-click in the TabStrip. Built and run on the window thread; actions
// that touch the engine (reload, duplicate, close, move to a new window) are posted to the Core thread, while
// pin/group/order are window-side operations on the TabStrip's own model.
void BrowserWindow::show_tab_context_menu(BMessage const& message)
{
    uint64 tab_id = 0;
    if (message.FindUInt64("tab", &tab_id) != B_OK)
        return;
    auto it = m_tabs.find(tab_id);
    if (it == m_tabs.end())
        return;
    auto url = it->value.url;

    bool pinned = m_tab_strip->is_pinned(tab_id);
    i32 group_id = m_tab_strip->group_of(tab_id);

    auto* popup = new BPopUpMenu("tab menu", false, false);
    auto add = [](BMenu* menu, char const* label, int32 action, bool enabled = true) {
        auto* item_message = new BMessage('tbma');
        item_message->AddInt32("action", action);
        auto* item = new BMenuItem(label, item_message);
        item->SetEnabled(enabled);
        menu->AddItem(item);
    };

    add(popup, "Reload", TabReload);
    add(popup, "Duplicate", TabDuplicate);
    add(popup, pinned ? "Unpin Tab" : "Pin Tab", TabTogglePin);

    popup->AddSeparatorItem();
    auto* group_menu = new BMenu("Tab Group");
    add(group_menu, "New Group", TabNewGroup, !pinned);
    if (group_id >= 0) {
        add(group_menu, "Collapse / Expand Group", TabToggleCollapse);
        add(group_menu, "Remove from Group", TabUngroup);
    }
    popup->AddItem(group_menu);

    popup->AddSeparatorItem();
    add(popup, "Close Tab", TabClose, !pinned);
    add(popup, "Close Other Tabs", TabCloseOthers);
    add(popup, "Close Tabs to the Right", TabCloseToRight);
    popup->AddSeparatorItem();
    add(popup, "Move Tab to New Window", TabMoveToNewWindow);

    BPoint where(message.GetInt32("x", 0), message.GetInt32("y", 0));
    BMenuItem* chosen = popup->Go(where, false, true, false);
    int32 action = 0;
    if (chosen != nullptr && chosen->Message() != nullptr)
        chosen->Message()->FindInt32("action", &action);
    delete popup;

    switch (action) {
    case TabReload:
        post_to_tab(tab_id, [](Tab& tab) { tab.reload_or_stop(); });
        break;
    case TabDuplicate:
        post_to_model([url](WindowModel& model) {
            auto& tab = model.create_new_tab(Web::HTML::ActivateTab::Yes);
            if (auto input = String::from_utf8(url.view()); !input.is_error() && !input.value().is_empty())
                tab.navigate_from_user_input(input.release_value());
        });
        break;
    case TabTogglePin:
        m_tab_strip->toggle_pinned(tab_id);
        break;
    case TabNewGroup:
        m_tab_strip->new_group_from_tab(tab_id);
        break;
    case TabToggleCollapse:
        if (auto group = m_tab_strip->group_of(tab_id); group >= 0)
            m_tab_strip->toggle_group_collapsed(group);
        break;
    case TabUngroup:
        m_tab_strip->remove_tab_from_group(tab_id);
        break;
    case TabClose:
        post_to_model([tab_id](WindowModel& model) { model.request_close_tab(tab_id); });
        break;
    case TabCloseOthers:
        for (auto id : m_tab_strip->tab_order()) {
            if (id == tab_id || m_tab_strip->is_pinned(id))
                continue;
            post_to_model([id](WindowModel& model) { model.request_close_tab(id); });
        }
        break;
    case TabCloseToRight: {
        bool after = false;
        for (auto id : m_tab_strip->tab_order()) {
            if (id == tab_id) {
                after = true;
                continue;
            }
            if (!after || m_tab_strip->is_pinned(id))
                continue;
            post_to_model([id](WindowModel& model) { model.request_close_tab(id); });
        }
        break;
    }
    case TabMoveToNewWindow:
        post_to_model([url, tab_id](WindowModel& model) {
            auto& window = Application::the().new_window({ WebView::Application::settings().new_tab_page_url() });
            if (auto input = String::from_utf8(url.view()); !input.is_error() && !input.value().is_empty()) {
                if (auto* tab = window.current_tab())
                    tab->navigate_from_user_input(input.release_value());
            }
            model.request_close_tab(tab_id);
        });
        break;
    default:
        break;
    }
}

// Command+Shift+T: reopen the most recently closed tab in this window, loading its last URL into a fresh tab.
void BrowserWindow::reopen_closed_tab()
{
    if (m_closed_tabs.is_empty())
        return;
    auto url = m_closed_tabs.take_last();
    post_to_model([url](WindowModel& model) {
        auto& tab = model.create_new_tab(Web::HTML::ActivateTab::Yes);
        if (auto input = String::from_utf8(url.view()); !input.is_error() && !input.value().is_empty())
            tab.navigate_from_user_input(input.release_value());
    });
}

// Builds a native menu level from the serialized tree (Tab::serialize_menu_level). Leading, trailing and repeated
// separators are dropped so hiding the engine's invisible actions cannot leave a stray divider.
void BrowserWindow::populate_context_menu(BMenu* menu, BMessage const& level)
{
    bool separator_pending = false;
    BMessage item;
    for (int32 i = 0; level.FindMessage("item", i, &item) == B_OK; ++i) {
        auto item_kind = item.GetInt32("kind", 0);
        if (item_kind == 2) {
            separator_pending = menu->CountItems() > 0;
            continue;
        }
        if (item_kind == 1) {
            auto* submenu = new BMenu(item.GetString("title", ""));
            populate_context_menu(submenu, item);
            if (submenu->CountItems() == 0) {
                delete submenu;
                continue;
            }
            if (separator_pending) {
                menu->AddSeparatorItem();
                separator_pending = false;
            }
            menu->AddItem(submenu);
            continue;
        }
        auto* action_message = new BMessage(kMsgContextMenuAction);
        action_message->AddInt32("index", item.GetInt32("index", -1));
        auto* menu_item = new BMenuItem(item.GetString("label", ""), action_message);
        menu_item->SetEnabled(item.GetBool("enabled", true));
        if (item.GetBool("checkable", false))
            menu_item->SetMarked(item.GetBool("checked", false));
        if (separator_pending) {
            menu->AddSeparatorItem();
            separator_pending = false;
        }
        menu->AddItem(menu_item);
    }
}


// Fullscreen is a window-thread transition. Haiku's BWindow has no SetFullScreen, so it is done by hand the way
// native apps do: save the frame and decorator, drop the border, and grow to the screen; the whole chrome bar is
// hidden so the page fills the window, and the engine is told its viewport is now fullscreen so the fullscreen
// element sizes to it. The page keeps key focus so Escape reaches WebContent, whose own "fully exit fullscreen"
// (and Document.exitFullscreen()) calls back through kMsgExitFullscreen.
void BrowserWindow::enter_fullscreen(u64 tab_id)
{
    if (m_fullscreen)
        return;
    m_fullscreen = true;
    m_restore_frame = Frame();
    m_restore_look = Look();
    if (m_chrome && !m_chrome->IsHidden(m_chrome))
        m_chrome->Hide();
    SetLook(B_NO_BORDER_WINDOW_LOOK);
    BScreen screen(this);
    BRect screen_frame = screen.Frame();
    MoveTo(screen_frame.left, screen_frame.top);
    ResizeTo(screen_frame.Width(), screen_frame.Height());
    if (m_current_tab_id.has_value()) {
        if (auto it = m_tabs.find(*m_current_tab_id); it != m_tabs.end())
            it->value.page_view->MakeFocus(true);
    }
    post_to_tab(tab_id, [](Tab& tab) { tab.view().set_is_fullscreen(Web::ViewportIsFullscreen::Yes); });
    dbgln("Ladybird(Haiku): entered fullscreen, window now {}x{}", (int)Frame().Width(), (int)Frame().Height());
}

void BrowserWindow::exit_fullscreen(u64 tab_id)
{
    if (!m_fullscreen)
        return;
    m_fullscreen = false;
    SetLook(m_restore_look);
    if (m_chrome && m_chrome->IsHidden(m_chrome))
        m_chrome->Show();
    MoveTo(m_restore_frame.left, m_restore_frame.top);
    ResizeTo(m_restore_frame.Width(), m_restore_frame.Height());
    post_to_tab(tab_id, [](Tab& tab) { tab.view().set_is_fullscreen(Web::ViewportIsFullscreen::No); });
    dbgln("Ladybird(Haiku): exited fullscreen, window restored to {}x{}", (int)Frame().Width(), (int)Frame().Height());
}

// Shows or hides the crash overlay for a tab. The overlay is a child of that tab's PageView, so it is only
// on screen while its tab is the visible card -- a background tab's crash screen appears when the user switches
// to it -- and it is destroyed with the PageView when the tab closes. B_FOLLOW_ALL_SIDES keeps it over the whole
// content area as the window resizes.
void BrowserWindow::update_crash_overlay(TabState& state)
{
    if (state.crash_active) {
        if (state.crash_overlay == nullptr) {
            state.crash_overlay = new CrashOverlay(new BMessage(kMsgReloadOrStop));
            state.crash_overlay->SetResizingMode(B_FOLLOW_ALL_SIDES);
            state.page_view->AddChild(state.crash_overlay);
        }
        state.crash_overlay->MoveTo(0, 0);
        state.crash_overlay->ResizeTo(state.page_view->Bounds().Width(), state.page_view->Bounds().Height());
        state.crash_overlay->set_failed_url(state.crash_url.characters());
        if (state.crash_overlay->IsHidden(state.crash_overlay))
            state.crash_overlay->Show();
    } else if (state.crash_overlay != nullptr && !state.crash_overlay->IsHidden(state.crash_overlay)) {
        state.crash_overlay->Hide();
    }
}

// Create the console on first use, or raise it if it was hidden. It is a sibling window on its own looper; the
// BrowserWindow drives it entirely through BMessages, so no BView is touched across threads.
void BrowserWindow::show_console_window()
{
    if (m_console_window == nullptr) {
        BRect frame = Frame();
        frame.OffsetBy(48, 48);
        frame.right = frame.left + 640;
        frame.bottom = frame.top + 420;
        m_console_window = new ConsoleWindow(frame, BMessenger(this));
        m_console_window->Show(); // starts the looper and shows the window
    } else if (m_console_window->Lock()) {
        if (m_console_window->IsHidden())
            m_console_window->Show();
        m_console_window->Activate(true);
        m_console_window->Unlock();
    }
    reset_console_to_current_tab();
}

void BrowserWindow::reset_console_to_current_tab()
{
    if (m_console_window == nullptr)
        return;
    BMessage reset(kMsgConsoleReset);
    if (m_current_tab_id.has_value()) {
        if (auto it = m_tabs.find(*m_current_tab_id); it != m_tabs.end())
            reset.AddString("title", it->value.url.characters());
    }
    BMessenger(m_console_window).SendMessage(&reset);
}

void BrowserWindow::forward_to_console(int32 kind, char const* level, char const* text)
{
    if (m_console_window == nullptr)
        return;
    BMessage append(kMsgConsoleAppend);
    append.AddInt32("kind", kind);
    if (level != nullptr)
        append.AddString("level", level);
    append.AddString("text", text != nullptr ? text : "");
    BMessenger(m_console_window).SendMessage(&append);
}

void BrowserWindow::MessageReceived(BMessage* message)
{
    uint64 tab_id = 0;
    message->FindUInt64("tab", &tab_id);
    auto is_current = m_current_tab_id == tab_id;

    switch (message->what) {
    // ---- From the WindowModel (Core thread) ----
    case kMsgTabAdded:
        add_tab(*message);
        return;
    case kMsgTabRemoved:
        remove_tab(tab_id);
        return;
    case kMsgTabActivated:
        activate_tab(tab_id, message->GetBool("activate_window", false));
        return;
    case kMsgTabTitle:
        if (auto it = m_tabs.find(tab_id); it != m_tabs.end()) {
            it->value.title = message->GetString("title", "");
            m_tab_strip->set_label(tab_id, it->value.title);
            if (is_current)
                apply_current_tab_state();
        }
        return;
    case kMsgTabUrl:
        if (auto it = m_tabs.find(tab_id); it != m_tabs.end()) {
            it->value.url = message->GetString("url", "");
            if (is_current) {
                set_location_text(it->value.url);
                update_security_indicator();
            }
        }
        return;
    case kMsgTabNavState:
        if (auto it = m_tabs.find(tab_id); it != m_tabs.end()) {
            it->value.can_go_back = message->GetBool("back", false);
            it->value.can_go_forward = message->GetBool("forward", false);
            if (is_current)
                apply_current_tab_state();
        }
        return;
    case kMsgTabLoading:
        if (auto it = m_tabs.find(tab_id); it != m_tabs.end()) {
            it->value.loading = message->GetBool("loading", false);
            m_tab_strip->set_loading(tab_id, it->value.loading);
            if (is_current)
                apply_current_tab_state();
        }
        return;
    case kMsgTabFavicon:
        if (m_tabs.contains(tab_id)) {
            if (message->GetBool("has", false)) {
                int32 w = message->GetInt32("w", 0);
                int32 h = message->GetInt32("h", 0);
                void const* data = nullptr;
                ssize_t length = 0;
                if (w > 0 && h > 0 && message->FindData("bits", B_RAW_TYPE, &data, &length) == B_OK
                    && length >= static_cast<ssize_t>(w) * h * 4) {
                    auto* bitmap = new BBitmap(BRect(0, 0, w - 1, h - 1), B_RGBA32);
                    bitmap->SetBits(data, static_cast<int32>(w) * h * 4, 0, B_RGBA32);
                    m_tab_strip->set_favicon(tab_id, bitmap);
                }
            } else {
                m_tab_strip->set_favicon(tab_id, nullptr);
            }
        }
        return;
    case kMsgTabAudio:
        if (m_tabs.contains(tab_id))
            m_tab_strip->set_audio(tab_id, message->GetBool("playing", false), message->GetBool("muted", false));
        return;
    case kMsgToggleTabMute:
        post_to_tab(tab_id, [](Tab& tab) { tab.toggle_mute(); });
        return;
    case kMsgTabCrash:
        if (auto it = m_tabs.find(tab_id); it != m_tabs.end()) {
            it->value.crash_active = message->GetBool("active", false);
            if (it->value.crash_active)
                it->value.crash_url = message->GetString("url", "");
            update_crash_overlay(it->value);
        }
        return;
    case kMsgCloseWindowNow:
        m_may_quit = true;
        PostMessage(B_QUIT_REQUESTED);
        return;
    case kMsgShowAlert:
    case kMsgShowConfirm:
    case kMsgShowPrompt: {
        auto dialog_id = message->GetUInt64("dialog", 0);
        auto const* origin = message->GetString("origin", "");
        auto const* text = message->GetString("message", "");
        BMessenger panel;
        if (message->what == kMsgShowAlert)
            panel = show_alert(BMessenger(this), tab_id, dialog_id, origin, text);
        else if (message->what == kMsgShowConfirm)
            panel = show_confirm(BMessenger(this), tab_id, dialog_id, origin, text);
        else
            panel = show_prompt(BMessenger(this), tab_id, dialog_id, origin, text, message->GetString("default", ""));
        m_open_dialogs.set(dialog_id, panel);
        return;
    }
    case kMsgDismissDialogs:
        // Already resolved on the Core side (tab closing, WebDriver); take the panel down.
        if (auto panel = m_open_dialogs.take(message->GetUInt64("dialog", 0)); panel.has_value() && panel->IsValid())
            panel->SendMessage(B_QUIT_REQUESTED);
        return;
    case kMsgShowColorPicker: {
        auto picker_id = message->GetUInt64("picker", 0);
        auto panel = show_color_picker(BMessenger(this), tab_id, picker_id,
            static_cast<uint8>(message->GetInt32("r", 0)),
            static_cast<uint8>(message->GetInt32("g", 0)),
            static_cast<uint8>(message->GetInt32("b", 0)));
        m_open_color_pickers.set(picker_id, panel);
        return;
    }
    case kMsgDismissColorPicker:
        if (auto panel = m_open_color_pickers.take(message->GetUInt64("picker", 0)); panel.has_value() && panel->IsValid())
            panel->SendMessage(B_QUIT_REQUESTED);
        return;
    case kMsgConfirmQuit:
        show_quit_confirmation(BMessenger(this), message->GetString("reason", ""));
        return;
    case kMsgShowFilePicker: {
        clear_file_picker(); // one picker per window; a file input needs a click, which only the focused tab has
        auto picker = show_file_picker(BMessenger(this), *message);
        m_file_picker = picker.panel;
        m_file_picker_filter = picker.filter;
        m_file_picker_pending = true;
        m_file_picker_tab = tab_id;
        m_file_picker_id = message->GetUInt64("picker", 0);
        return;
    }
    case kMsgDismissFilePicker:
        // Core already resolved the view (the tab is closing); just take the panel down.
        if (m_file_picker_pending && m_file_picker_id == message->GetUInt64("picker", 0))
            clear_file_picker();
        return;
    case kMsgShowSelectDropdown:
        show_select_dropdown(tab_id, *message);
        return;
    case kMsgShowContextMenu:
        show_context_menu(*message);
        return;
    case kMsgShowTabMenu:
        show_tab_context_menu(*message);
        return;
    case kMsgCmdReopenClosedTab:
        reopen_closed_tab();
        return;
    case kMsgEnterFullscreen:
        enter_fullscreen(tab_id);
        return;
    case kMsgExitFullscreen:
        exit_fullscreen(tab_id);
        return;
    case kMsgThemeColor:
        if (auto it = m_tabs.find(tab_id); it != m_tabs.end()) {
            it->value.has_theme_color = message->GetBool("has", false);
            if (it->value.has_theme_color)
                it->value.theme_color = rgb_color { static_cast<uint8>(message->GetInt32("r", 0)), static_cast<uint8>(message->GetInt32("g", 0)), static_cast<uint8>(message->GetInt32("b", 0)), 255 };
            if (is_current)
                apply_theme_color(it->value);
        }
        return;
    case kMsgExternalUrl: {
        // The engine resolved a launcher and holds the navigation until on_complete runs; this only raises the
        // native confirm dialog (blocking, like the <select> menu) and relays the choice to the Core thread.
        auto request_id = message->GetUInt64("req", 0);
        BString body;
        body << message->GetString("initiator", "This page") << " wants to open a "
             << message->GetString("scheme", "") << ": link with " << message->GetString("app", "another application")
             << ".\n\n" << message->GetString("url", "");
        auto* alert = new BAlert("Open external application?", body.String(), "Cancel", "Open", nullptr, B_WIDTH_AS_USUAL, B_WARNING_ALERT);
        alert->SetShortcut(0, B_ESCAPE);
        int32 which = alert->Go();
        bool accepted = which == 1;
        post_to_tab(tab_id, [request_id, accepted](Tab& tab) { tab.external_url_confirmation_closed(request_id, accepted); });
        return;
    }

    // ---- Omnibox suggestions (Core -> window) ----
    case kMsgOmniSuggestions:
        show_suggestions(*message);
        return;

    // ---- Dialog replies ----
    case kMsgAlertClosed: {
        auto dialog_id = message->GetUInt64("dialog", 0);
        m_open_dialogs.remove(dialog_id);
        post_to_tab(tab_id, [dialog_id](Tab& tab) { tab.alert_closed(dialog_id); });
        return;
    }
    case kMsgConfirmClosed: {
        auto dialog_id = message->GetUInt64("dialog", 0);
        auto accepted = message->GetInt32("which", 0) == 1;
        m_open_dialogs.remove(dialog_id);
        post_to_tab(tab_id, [dialog_id, accepted](Tab& tab) { tab.confirm_closed(dialog_id, accepted); });
        return;
    }
    case kMsgPromptClosed: {
        auto dialog_id = message->GetUInt64("dialog", 0);
        Optional<String> text;
        if (message->GetBool("accepted", false)) {
            if (auto utf8 = String::from_utf8(StringView { message->GetString("text", ""), strlen(message->GetString("text", "")) }); !utf8.is_error())
                text = utf8.release_value();
        }
        m_open_dialogs.remove(dialog_id);
        post_to_tab(tab_id, [dialog_id, text = move(text)](Tab& tab) mutable { tab.prompt_closed(dialog_id, move(text)); });
        return;
    }
    case kMsgColorPickerChanged: {
        auto picker_id = message->GetUInt64("picker", 0);
        Gfx::Color color(static_cast<u8>(message->GetInt32("r", 0)), static_cast<u8>(message->GetInt32("g", 0)), static_cast<u8>(message->GetInt32("b", 0)));
        post_to_tab(tab_id, [picker_id, color](Tab& tab) { tab.color_picker_changed(picker_id, color); });
        return;
    }
    case kMsgColorPickerClosed: {
        auto picker_id = message->GetUInt64("picker", 0);
        Optional<Gfx::Color> color;
        if (message->GetBool("accepted", false))
            color = Gfx::Color(static_cast<u8>(message->GetInt32("r", 0)), static_cast<u8>(message->GetInt32("g", 0)), static_cast<u8>(message->GetInt32("b", 0)));
        m_open_color_pickers.remove(picker_id);
        post_to_tab(tab_id, [picker_id, color](Tab& tab) { tab.color_picker_closed(picker_id, color); });
        return;
    }
    case kMsgQuitConfirmed:
        if (message->GetInt32("which", 0) == 1)
            Application::post_to_core([] { Application::the().quit_confirmed(); });
        return;
    case kMsgFilePicked: {
        // BFilePanel OK. Convert the chosen entry_refs to paths, resolve on the Core thread, then drop the panel.
        if (!m_file_picker_pending || m_file_picker_id != message->GetUInt64("picker", 0))
            return;
        Vector<ByteString> paths;
        entry_ref ref;
        for (int32 i = 0; message->FindRef("refs", i, &ref) == B_OK; ++i) {
            BPath path;
            if (BEntry(&ref, true).GetPath(&path) == B_OK)
                paths.append(ByteString { path.Path() });
        }
        auto picker_id = m_file_picker_id;
        auto picker_tab = m_file_picker_tab;
        clear_file_picker();
        post_to_tab(picker_tab, [picker_id, paths = move(paths)](Tab& tab) mutable {
            tab.file_picker_closed(picker_id, move(paths));
        });
        return;
    }
    case B_CANCEL:
        // BFilePanel cancelled or closed. "old_what" tells it apart from any other cancel-capable panel.
        if (m_file_picker_pending && message->GetInt32("old_what", 0) == static_cast<int32>(kMsgFilePicked)) {
            auto picker_id = m_file_picker_id;
            auto picker_tab = m_file_picker_tab;
            clear_file_picker();
            post_to_tab(picker_tab, [picker_id](Tab& tab) { tab.file_picker_closed(picker_id, {}); });
        }
        return;

    // ---- Controls and shortcuts ----
    case kMsgBack:
        post_to_current_tab([](Tab& tab) { tab.go_back(); });
        return;
    case kMsgForward:
        post_to_current_tab([](Tab& tab) { tab.go_forward(); });
        return;
    case kMsgCmdShowHistory:
        post_to_model([](WindowModel& model) { model.show_history(); });
        return;
    case kMsgNavMenuRequest: {
        auto direction = message->GetInt32("direction", -1);
        auto x = message->GetFloat("x", 0);
        auto y = message->GetFloat("y", 0);
        post_to_current_tab([direction, x, y](Tab& tab) { tab.request_history_menu(direction, x, y); });
        return;
    }
    case kMsgHistoryMenu:
        show_history_menu(*message);
        return;
    case kMsgReloadOrStop:
        post_to_current_tab([](Tab& tab) { tab.reload_or_stop(); });
        return;
    case kMsgNewTab:
        post_to_model([](WindowModel& model) {
            model.new_tab_from_url(WebView::Application::settings().new_tab_page_url(), Web::HTML::ActivateTab::Yes);
        });
        m_location->MakeFocus(true);
        return;
    case kMsgCmdShowSettings:
        // about:settings is the upstream WebView::Settings-backed WebUI; reuse an open
        // settings tab if there is one, otherwise open it in a new foreground tab.
        post_to_model([](WindowModel& model) {
            if (!model.activate_tab_with_url(URL::about_settings()))
                model.new_tab_from_url(URL::about_settings(), Web::HTML::ActivateTab::Yes);
        });
        return;
    case kMsgCloseCurrentTab:
        post_to_model([](WindowModel& model) { model.request_close_current_tab(); });
        return;
    case kMsgCloseTab:
        post_to_model([tab_id](WindowModel& model) { model.request_close_tab(tab_id); });
        return;
    case kMsgSelectTab:
        post_to_model([tab_id](WindowModel& model) { model.activate_tab(tab_id); });
        return;
    case kMsgFocusLocation:
        focus_and_restore_location();
        return;
    case kMsgLocationEdited:
        location_text_edited();
        return;
    case kMsgOmniStep:
        move_suggestion_selection(message->GetInt32("dir", 0));
        return;
    case kMsgOmniChosen:
        choose_suggestion(message->GetInt32("row", -1));
        return;
    case kMsgOmniDismiss:
        if (m_suggestions != nullptr && m_suggestions->is_showing())
            close_suggestions();
        else
            focus_and_restore_location();
        return;
    case kMsgCmdSiteInfo:
        open_site_info();
        return;
    case kMsgNavigate: {
        // A highlighted suggestion (arrow-selected row) wins over the raw typed text.
        ByteString chosen_text;
        if (m_suggestions != nullptr && m_suggestions->is_showing()) {
            if (auto row = m_suggestions->selected_row(); row >= 0 && static_cast<size_t>(row) < m_suggestion_nav.size())
                chosen_text = m_suggestion_nav[row];
        }
        close_suggestions();
        auto const* field_text = message->GetString("text", "");
        auto source = chosen_text.is_empty() ? ByteString { field_text } : chosen_text;
        auto input = String::from_utf8(StringView { source.characters(), source.length() });
        if (input.is_error() || input.value().is_empty())
            return;
        // Hand focus to the page first, so the URL the navigation reports can replace the typed text.
        if (m_current_tab_id.has_value()) {
            if (auto it = m_tabs.find(*m_current_tab_id); it != m_tabs.end())
                it->value.page_view->MakeFocus(true);
        }
        post_to_current_tab([input = input.release_value()](Tab& tab) {
            tab.cancel_autocomplete();
            tab.navigate_from_user_input(input);
        });
        return;
    }

    // ---- Menu bar commands owned by this track ----
    case kMsgCmdNewWindow:
        open_new_window();
        return;
    case kMsgCmdAbout:
        show_about_box();
        return;
    case kMsgCmdZoomIn:
        adjust_zoom(ZoomAction::In);
        return;
    case kMsgCmdZoomOut:
        adjust_zoom(ZoomAction::Out);
        return;
    case kMsgCmdZoomReset:
        adjust_zoom(ZoomAction::Reset);
        return;
    case kMsgZoomChanged:
        if (auto it = m_tabs.find(tab_id); it != m_tabs.end()) {
            it->value.zoom_level = message->GetDouble("zoom", 1.0);
            if (is_current)
                update_zoom_indicator(it->value.zoom_level);
        }
        return;
    case B_CUT:
    case B_COPY:
    case B_PASTE:
    case B_SELECT_ALL:
        route_edit_command(message->what);
        return;


    // ---- Find in page (issue #7) ----
    case kMsgCmdFindInPage:
        show_find_bar();
        return;
    case kMsgCmdFindNext:
        if (m_find_bar->IsHidden(m_find_bar))
            show_find_bar();
        post_to_current_tab([](Tab& tab) { tab.find_in_page_next(); });
        return;
    case kMsgCmdFindPrevious:
        if (m_find_bar->IsHidden(m_find_bar))
            show_find_bar();
        post_to_current_tab([](Tab& tab) { tab.find_in_page_previous(); });
        return;
    case kMsgFindQueryChanged:
        find_query_changed();
        return;
    case kMsgFindClose:
        hide_find_bar();
        return;
    case kMsgFindResult:
        if (auto it = m_tabs.find(tab_id); it != m_tabs.end()) {
            bool has = message->GetBool("has", false);
            i64 current = message->GetInt64("current", 0);
            i64 total = message->GetInt64("total", -1);
            it->value.find_has_result = has;
            it->value.find_current = current;
            it->value.find_total = total;
            if (is_current && m_find_bar != nullptr && !m_find_bar->IsHidden(m_find_bar))
                m_find_bar->update_result(has, current, total);
        }
        return;

    case kMsgCmdShowDownloads:
        Application::post_to_core([] { Application::the().show_downloads(); });
        return;

    case kMsgCmdAddBookmark:
        add_bookmark_for_current_tab();
        return;
    case kMsgCmdToggleBookmarksBar:
        toggle_bookmarks_bar();
        return;
    case kMsgCmdShowBookmarks:
        show_bookmarks_manager();
        return;
    case kMsgBookmarksChanged:
        apply_bookmarks(*message);
        return;
    case kMsgBookmarkBarClicked:
    case kMsgBookmarkOpen: {
        auto const* url = message->GetString("url", "");
        auto input = String::from_utf8(StringView { url, strlen(url) });
        if (!input.is_error() && !input.value().is_empty()) {
            if (m_current_tab_id.has_value()) {
                if (auto it = m_tabs.find(*m_current_tab_id); it != m_tabs.end())
                    it->value.page_view->MakeFocus(true);
            }
            post_to_current_tab([input = input.release_value()](Tab& tab) { tab.navigate_from_user_input(input); });
        }
        if (message->what == kMsgBookmarkOpen)
            Activate(true);
        return;
    }
    case kMsgBookmarkAddConfirmed: {
        BString url(message->GetString("url", ""));
        BString title(message->GetString("title", ""));
        BMessenger self(this);
        Application::post_to_core([self, url, title]() {
            bookmark_add(url, title);
            BMessage changed(kMsgBookmarksChanged);
            serialize_bookmarks_into(changed);
            self.SendMessage(&changed);
        });
        return;
    }
    case kMsgBookmarkEditConfirmed: {
        BString id(message->GetString("id", ""));
        BString url(message->GetString("url", ""));
        BString title(message->GetString("title", ""));
        BMessenger self(this);
        Application::post_to_core([self, id, url, title]() {
            bookmark_edit(id, url, title);
            BMessage changed(kMsgBookmarksChanged);
            serialize_bookmarks_into(changed);
            self.SendMessage(&changed);
        });
        return;
    }
    case kMsgBookmarkRemove: {
        BString id(message->GetString("id", ""));
        BMessenger self(this);
        Application::post_to_core([self, id]() {
            bookmark_remove(id);
            BMessage changed(kMsgBookmarksChanged);
            serialize_bookmarks_into(changed);
            self.SendMessage(&changed);
        });
        return;
    }
    case kMsgBookmarkManagerClosed:
        m_bookmarks_manager_open = false;
        m_bookmarks_manager = BMessenger();
        return;
    case kMsgCmdPrint:
        start_print_current_tab();
        return;
    case kMsgPrintReady: {
        BString path;
        if (message->FindString("path", &path) == B_OK && path.Length() > 0) {
            print_image_file(path.String(), "Ladybird");
            BEntry entry(path.String());
            entry.Remove(); // the screenshot was a transient for printing
        }
        return;
    }

    // ---- DevTools / view-source / console (issue #7) ----
    case kMsgCmdViewSource:
        // The engine highlights the source and opens it in a new tab itself; the chrome only asks.
        post_to_current_tab([](Tab& tab) { tab.view_source(); });
        return;
    case kMsgCmdToggleDevTools: {
        // Enabling/disabling the Firefox DevTools server is an application-wide, Core-thread operation. The new
        // state (and its loopback address) is reported back by the on_devtools_enabled/disabled hooks; only the
        // error path is reported from here.
        auto model_id = m_model_id;
        Application::post_to_core([model_id] {
            if (auto result = WebView::Application::the().toggle_devtools_enabled(); result.is_error()) {
                if (auto* model = Application::the().window_model(model_id)) {
                    BMessage status(kMsgDevToolsStatus);
                    status.AddString("error", ByteString::formatted("{}", result.error()).characters());
                    model->send_to_window(status);
                }
            }
        });
        return;
    }
    case kMsgCmdShowConsole:
        show_console_window();
        return;
    case kMsgDevToolsStatus: {
        char const* error = nullptr;
        ByteString body;
        if (message->FindString("error", &error) == B_OK && error != nullptr && error[0] != '\0') {
            body = ByteString::formatted("Could not start the DevTools server: {}", error);
        } else if (message->GetBool("enabled", false)) {
            body = ByteString::formatted(
                "DevTools server listening on 127.0.0.1:{}.\n\nAttach a Firefox about:debugging client to this "
                "address. The server binds to loopback only and is not reachable from other machines.",
                message->GetInt32("port", 0));
        } else {
            body = "DevTools server stopped.";
        }
        // Go(nullptr) runs the alert on its own looper and deletes it; the window thread never blocks.
        auto* alert = new BAlert("DevTools", body.characters(), "OK", nullptr, nullptr, B_WIDTH_AS_USUAL, B_INFO_ALERT);
        alert->Go(nullptr);
        return;
    }
    case kMsgConsoleMessage:
        if (is_current)
            forward_to_console(0, message->GetString("level", "log"), message->GetString("text", ""));
        return;
    case kMsgConsoleResult:
        if (is_current)
            forward_to_console(1, nullptr, message->GetString("text", ""));
        return;
    case kMsgConsoleInput: {
        auto const* text = message->GetString("text", "");
        auto input = String::from_utf8(StringView { text, strlen(text) });
        if (input.is_error() || input.value().is_empty())
            return;
        post_to_current_tab([input = input.release_value()](Tab& tab) { tab.js_console_input(input); });
        return;
    }


    // ---- Private windows and profiles (issue #7) ----
    case kMsgCmdNewPrivateWindow:
        // Shared command owned by this track: open a new window whose views use the engine's ephemeral session.
        Application::post_to_core([] {
            Application::the().new_window({ WebView::Application::settings().new_tab_page_url() }, {}, WebView::IsPrivate::Yes);
        });
        return;
    case kMsgShowProfilePrompt:
        open_profile_prompt();
        return;
    case kMsgNewProfileWindow: {
        ByteString name { message->GetString("profile", "") };
        Application::post_to_core([name = move(name)]() mutable { Application::the().launch_profile_window(move(name)); });
        return;
    }
    default:
        BWindow::MessageReceived(message);
    }
}

void BrowserWindow::show_find_bar()
{
    if (!m_current_tab_id.has_value())
        return;
    auto it = m_tabs.find(*m_current_tab_id);
    if (it == m_tabs.end())
        return;
    it->value.find_open = true;
    if (m_find_bar->IsHidden(m_find_bar))
        m_find_bar->Show();
    m_find_bar->set_query(it->value.find_query);
    m_find_bar->set_match_case(it->value.find_match_case);
    m_find_bar->update_result(it->value.find_has_result, it->value.find_current, it->value.find_total);
    m_find_bar->focus_field();
    // Re-run any stored query so the match count reflects the page as it is now.
    if (!it->value.find_query.is_empty())
        find_query_changed();
}

void BrowserWindow::hide_find_bar()
{
    if (m_current_tab_id.has_value()) {
        if (auto it = m_tabs.find(*m_current_tab_id); it != m_tabs.end()) {
            it->value.find_open = false;
            it->value.find_has_result = false;
        }
    }
    if (m_find_bar != nullptr && !m_find_bar->IsHidden(m_find_bar))
        m_find_bar->Hide();
    // Drop the engine's highlight and hand key focus back to the page.
    post_to_current_tab([](Tab& tab) { tab.find_in_page_end(); });
    if (m_current_tab_id.has_value()) {
        if (auto it = m_tabs.find(*m_current_tab_id); it != m_tabs.end())
            it->value.page_view->MakeFocus(true);
    }
}

void BrowserWindow::find_query_changed()
{
    if (!m_current_tab_id.has_value() || m_find_bar == nullptr)
        return;
    auto it = m_tabs.find(*m_current_tab_id);
    if (it == m_tabs.end())
        return;
    auto query = m_find_bar->query();
    auto match_case = m_find_bar->match_case();
    it->value.find_query = query;
    it->value.find_match_case = match_case;
    if (query.is_empty()) {
        it->value.find_has_result = false;
        m_find_bar->update_result(false, 0, -1);
        post_to_current_tab([](Tab& tab) { tab.find_in_page_end(); });
        return;
    }
    post_to_current_tab([query, match_case](Tab& tab) { tab.find_in_page(query, match_case); });
}

void BrowserWindow::apply_find_state_to_bar()
{
    if (m_find_bar == nullptr)
        return;
    if (!m_current_tab_id.has_value()) {
        if (!m_find_bar->IsHidden(m_find_bar))
            m_find_bar->Hide();
        return;
    }
    auto it = m_tabs.find(*m_current_tab_id);
    if (it == m_tabs.end())
        return;
    if (it->value.find_open) {
        if (m_find_bar->IsHidden(m_find_bar))
            m_find_bar->Show();
        m_find_bar->set_query(it->value.find_query);
        m_find_bar->set_match_case(it->value.find_match_case);
        m_find_bar->update_result(it->value.find_has_result, it->value.find_current, it->value.find_total);
    } else if (!m_find_bar->IsHidden(m_find_bar)) {
        m_find_bar->Hide();
    }
}

bool BrowserWindow::QuitRequested()
{
    if (m_may_quit)
        return true;
    // Whether a tab may close (beforeunload) is a LibWebView question, so the Core thread decides. It runs Qt's
    // request_close() per tab and, once the model has no tabs, sends kMsgCloseWindowNow.
    post_to_model([](WindowModel& model) { model.request_close_window(); });
    return false;
}

void BrowserWindow::WindowActivated(bool active)
{
    BWindow::WindowActivated(active);
    if (!active) {
        close_suggestions();
        return;
    }
    Application::post_to_core([model_id = m_model_id] { Application::the().set_active_window(model_id); });
}

void BrowserWindow::request_bookmarks()
{
    BMessenger self(this);
    Application::post_to_core([self]() {
        BMessage changed(kMsgBookmarksChanged);
        serialize_bookmarks_into(changed);
        self.SendMessage(&changed);
    });
}

void BrowserWindow::apply_bookmarks(BMessage const& message)
{
    parse_bookmark_entries(message, m_bookmarks);
    m_bookmarks_bar_visible = message.GetBool("bar_visible", m_bookmarks_bar_visible);
    if (m_bookmarks_bar != nullptr) {
        m_bookmarks_bar->set_entries(m_bookmarks);
        if (m_bookmarks_bar_visible && m_bookmarks_bar->IsHidden(m_bookmarks_bar))
            m_bookmarks_bar->Show();
        else if (!m_bookmarks_bar_visible && !m_bookmarks_bar->IsHidden(m_bookmarks_bar))
            m_bookmarks_bar->Hide();
    }
    if (m_bookmarks_manager_open && m_bookmarks_manager.IsValid()) {
        BMessage refresh(kMsgBookmarkManagerRefresh);
        serialize_entries_into(refresh, m_bookmarks);
        m_bookmarks_manager.SendMessage(&refresh);
    }
}

void BrowserWindow::add_bookmark_for_current_tab()
{
    if (!m_current_tab_id.has_value())
        return;
    auto it = m_tabs.find(*m_current_tab_id);
    if (it == m_tabs.end())
        return;
    show_bookmark_edit_dialog(BMessenger(this), kMsgBookmarkAddConfirmed, BString(),
        BString(it->value.title.characters()), BString(it->value.url.characters()), "Add Bookmark");
}

void BrowserWindow::toggle_bookmarks_bar()
{
    m_bookmarks_bar_visible = !m_bookmarks_bar_visible;
    if (m_bookmarks_bar != nullptr) {
        if (m_bookmarks_bar_visible && m_bookmarks_bar->IsHidden(m_bookmarks_bar))
            m_bookmarks_bar->Show();
        else if (!m_bookmarks_bar_visible && !m_bookmarks_bar->IsHidden(m_bookmarks_bar))
            m_bookmarks_bar->Hide();
    }
    bool visible = m_bookmarks_bar_visible;
    Application::post_to_core([visible]() { set_bookmarks_bar_visible(visible); });
}

void BrowserWindow::show_bookmarks_manager()
{
    if (m_bookmarks_manager_open && m_bookmarks_manager.IsValid()) {
        BMessage refresh(kMsgBookmarkManagerRefresh);
        serialize_entries_into(refresh, m_bookmarks);
        m_bookmarks_manager.SendMessage(&refresh);
        return;
    }
    auto* window = new BookmarksWindow(BMessenger(this), m_bookmarks);
    m_bookmarks_manager = BMessenger(window);
    m_bookmarks_manager_open = true;
    window->Show();
}

}

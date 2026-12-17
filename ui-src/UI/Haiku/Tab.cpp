/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <AK/JsonValue.h>
#include <AK/StringBuilder.h>
#include <AK/StringUtils.h>
#include <AK/Utf16String.h>
#include <LibCore/EventLoop.h>
#include <LibGfx/Bitmap.h>
#include <LibJS/ConsoleLogLevel.h>
#include <LibWebCommon/HTML/FileFilter.h>
#include <LibWebCommon/HTML/SelectedFile.h>
#include <LibWebCommon/WebView/ConsoleOutput.h>
#include <LibWebView/Application.h>
#include <LibWebView/Menu.h>
#include <LibWebCommon/HTML/ColorPickerUpdateState.h>
#include <LibWebView/ExternalURLHandler.h>
#include <LibURL/Origin.h>
#include <LibWebView/URL.h>
#include <LibWebView/Utilities.h>
#include <UI/Haiku/Application.h>
#include <UI/Haiku/FindBar.h>
#include <UI/Haiku/DevToolsMessages.h>
#include <UI/Haiku/Messages.h>
#include <UI/Haiku/Tab.h>
#include <UI/Haiku/WindowModel.h>

#include <Message.h>
#include <TypeConstants.h>

namespace Ladybird {

namespace {

// Lower-case severity label for the console window. Mirrors the console spec's "levels" (LibJS/ConsoleLogLevel.h).
static char const* console_level_name(JS::ConsoleLogLevel level)
{
    switch (level) {
    case JS::ConsoleLogLevel::Debug:
        return "debug";
    case JS::ConsoleLogLevel::Info:
    case JS::ConsoleLogLevel::Dir:
    case JS::ConsoleLogLevel::DirXML:
        return "info";
    case JS::ConsoleLogLevel::Warn:
        return "warn";
    case JS::ConsoleLogLevel::Error:
    case JS::ConsoleLogLevel::Assert:
        return "error";
    case JS::ConsoleLogLevel::Trace:
        return "trace";
    default:
        return "log";
    }
}

}

// Per-view back/forward actions report their enabled state inline, on the thread that changed it -- the Core
// thread (LibWebView/Menu.cpp:43-51). The observer only republishes; it never touches a BView.
class NavigationActionObserver final : public WebView::Action::Observer {
public:
    AK_ALLOC_WITH_KMALLOC;

    explicit NavigationActionObserver(Function<void()> on_change)
        : m_on_change(move(on_change))
    {
    }

    virtual void on_enabled_state_changed(WebView::Action&) override { m_on_change(); }

private:
    Function<void()> m_on_change;
};

Tab::Tab(WindowModel& model, u64 id, Gfx::IntSize initial_viewport, Optional<WebView::CanonicalTraversable&> traversable)
    : m_model(model)
    , m_id(id)
    , m_view(WebViewBridge::create(initial_viewport, model.is_private(), traversable))
{
    VERIFY(Application::is_core_thread());
    install_view_callbacks();
}

// The actions are owned by the view (ViewImplementation.h:687-688) and their observers with them, so destroying the
// view destroys the observers too; nothing outlives the Tab.
Tab::~Tab()
{
    VERIFY(Application::is_core_thread());
    delete m_autocomplete;
}

void Tab::send(BMessage& message)
{
    message.AddUInt64("tab", m_id);
    m_model.send_to_window(message);
}

void Tab::install_view_callbacks()
{
    m_view->on_title_change = [this](Utf16String const&) { publish_title(); };
    m_view->on_url_change = [this](URL::URL const&) { publish_url(); publish_title(); };
    m_view->on_loading_state_change = [this](bool) { publish_loading_state(); };
    // Tab strip indicators (issue #7): favicon and audio play state. on_favicon_change hands an empty Optional
    // when the page has no icon (clear it); on_audio_play_state_changed fires when audio starts or stops.
    m_view->on_favicon_change = [this](Optional<Gfx::Bitmap const&> favicon) { publish_favicon(favicon); };
    m_view->on_audio_play_state_changed = [this](Web::HTML::AudioPlayState) { publish_audio_state(); };
    m_view->on_load_start = [this] {
        m_suppress_dialogs_until_navigation = false;
        // Clear any previous page's theme-color tint; a page with a theme-color re-tints when its meta parses.
        BMessage reset(kMsgThemeColor);
        reset.AddBool("has", false);
        send(reset);
    };
    m_view->on_activate_tab = [this] { m_model.activate_tab(m_id); };
    m_view->on_close = [this] { m_model.definitely_close_tab(m_id); }; // window.close() (Qt Tab.cpp:798-800)

    // Fullscreen API. The engine fires these for Element.requestFullscreen()/Document.exitFullscreen() and for
    // the Esc key as well -- LibWeb's EventHandler runs "fully exit fullscreen" on Escape (EventHandler.cpp) and
    // WebContentPage.cpp routes both exits through on_exit_fullscreen_window -- so the JS exit and Esc arrive
    // identically. The BWindow fullscreen transition is window-thread work, so it travels as a message; the
    // window drives set_is_fullscreen once it has applied the transition.
    m_view->on_fullscreen_window = [this] { BMessage message(kMsgEnterFullscreen); send(message); };
    m_view->on_exit_fullscreen_window = [this] { BMessage message(kMsgExitFullscreen); send(message); };

    // Must return the new view's handle synchronously (ViewImplementation.h:414), which is why tabs and their
    // views are created on the Core thread and the window is told afterwards. Popups open as tabs.
    m_view->on_new_web_view = [this](Web::HTML::ActivateTab activate_tab, Web::HTML::WebViewHints, WebView::CanonicalTraversable& traversable) -> String {
        return m_model.create_new_tab(activate_tab, traversable).view().handle();
    };

    m_view->navigate_back_action().add_observer(make<NavigationActionObserver>([this] { publish_navigation_state(); }));
    m_view->navigate_forward_action().add_observer(make<NavigationActionObserver>([this] { publish_navigation_state(); }));

    // A history traversal (back/forward button, shortcut, or the session-history menu) lands on a step that may be
    // several entries away; refresh the whole chrome state when it completes (Qt Tab.cpp:826). The title/url
    // callbacks above cover same-document cases; this covers the rest and keeps the toolbar in step.
    m_view->on_browser_history_traversal_complete = [this] { publish_chrome_state(); };

    // JavaScript dialogs. WebContentPage records a pending dialog before calling these hooks
    // (WebContentPage.cpp:2256-2265), so leaving them unset would hang the page on alert().
    m_view->on_request_alert = [this](Utf16String const& message) {
        if (m_suppress_dialogs_until_navigation) {
            m_view->alert_closed();
            return;
        }
        show_dialog(DialogType::Alert, message);
    };
    m_view->on_request_confirm = [this](Utf16String const& message) {
        if (m_suppress_dialogs_until_navigation) {
            m_view->confirm_closed(false);
            return;
        }
        show_dialog(DialogType::Confirm, message);
    };
    m_view->on_request_prompt = [this](Utf16String const& message, Utf16String const& default_text) {
        if (m_suppress_dialogs_until_navigation) {
            m_view->prompt_closed({});
            return;
        }
        show_dialog(DialogType::Prompt, message, default_text);
    };
    m_view->on_request_set_prompt_text = [this](Utf16String const& text) { m_pending_prompt_text = text; };
    // WebDriver's Accept/Dismiss Alert resolve the dialog here, on Core; the window only closes its panel.
    m_view->on_request_accept_dialog = [this] { resolve_pending_dialog(true); };
    m_view->on_request_dismiss_dialog = [this] { resolve_pending_dialog(false); };

    // <input type=file>. WebContent blocks the page until file_picker_closed() answers, so an unset hook would
    // hang every file input; a cancel still answers, with an empty selection.
    m_view->on_request_file_picker = [this](Web::HTML::FileFilter const& accepted_file_types, Web::HTML::AllowMultipleFiles allow_multiple) {
        request_file_picker(accepted_file_types, allow_multiple);
    };

    // Native <select> dropdown. The menu itself is a BPopUpMenu built and run on the window thread (nothing here
    // may touch a BView); the chosen option id, or none, returns through select_dropdown_closed(). The engine
    // holds the control open until exactly one of those arrives.
    m_view->on_request_select_dropdown = [this](Gfx::IntPoint content_position, i32 minimum_width, Vector<Web::HTML::SelectItem> items) {
        request_select_dropdown(content_position, minimum_width, move(items));
    };

    // <input type=color>: ViewImplementation.h hands us the current color and expects
    // color_picker_update(Optional<Color>, Update|Closed) back -- Update on each live change, Closed on dismiss.
    m_view->on_request_color_picker = [this](Gfx::Color current_color) {
        if (m_suppress_dialogs_until_navigation) {
            m_view->color_picker_update({}, Web::HTML::ColorPickerUpdateState::Closed);
            return;
        }
        m_pending_color_picker_id = m_next_color_picker_id++;
        BMessage request(kMsgShowColorPicker);
        request.AddUInt64("picker", m_pending_color_picker_id);
        request.AddInt32("r", current_color.red());
        request.AddInt32("g", current_color.green());
        request.AddInt32("b", current_color.blue());
        send(request);
    };

    // Render the engine's prebuilt context menus natively (issue #12).
    install_context_menu(ContextMenuKind::Page);
    install_context_menu(ContextMenuKind::Link);
    install_context_menu(ContextMenuKind::SelectedTextLink);
    install_context_menu(ContextMenuKind::Image);
    install_context_menu(ContextMenuKind::Media);

    // A dead WebContent process leaves the tab with no recovery path. LibWebView abandons the page and reports
    // the crash so the chrome can offer a reload: on_web_content_crashed fires once when the process is lost
    // (WebContentClient.cpp, deferred after handle_web_content_process_crash), and on_crash_overlay_state_change
    // tracks whether the crash screen should be up -- true once the page is abandoned, false again after a reload
    // has painted (ViewImplementation.cpp: set_crash_state, and the bitmap-swap reset in did_receive_paint).
    m_view->on_web_content_crashed = [this](WebView::ViewImplementation::WebContentCrashReason) {
        // The crashed document's process can no longer answer a dialog it opened; take any open panel down.
        discard_pending_dialog_after_crash();
    };
    m_view->on_crash_overlay_state_change = [this](bool active) { publish_crash_state(active); };

    // Find-in-page match counts (issue #7). The engine reports the active match index and the total after each
    // query, next or previous; forward both to the window's find bar.
    m_view->on_find_in_page = [this](size_t current_match_index, Optional<size_t> const& total_match_count) {
        publish_find_result(current_match_index, total_match_count);
    };

    // Console output (issue #7). Every document gets a console client that forwards its output here on the Core
    // thread (WebContent PageClient::initialize_js_console / did_output_js_console_message). Flatten each entry to
    // a level + text string the console window can show without touching a LibWebView type, and forward it.
    m_view->on_console_message = [this](WebView::ConsoleOutput output) {
        StringBuilder text;
        char const* level = "log";
        output.output.visit(
            [&](WebView::ConsoleLog const& log) {
                level = console_level_name(log.level);
                bool first = true;
                for (auto const& argument : log.arguments) {
                    if (!first)
                        text.append(' ');
                    first = false;
                    if (argument.is_string()) {
                        text.append(argument.as_string().bytes_as_string_view());
                    } else {
                        auto serialized = argument.serialized();
                        text.append(serialized.bytes_as_string_view());
                    }
                }
            },
            [&](WebView::ConsoleError const& error) {
                level = "error";
                text.appendff("{}: {}", error.name, error.message);
            },
            [&](WebView::ConsoleTrace const& trace) {
                level = "trace";
                text.append(trace.label.bytes_as_string_view());
            });
        BMessage message(kMsgConsoleMessage);
        message.AddString("level", level);
        message.AddString("text", text.to_byte_string().characters());
        send(message);
    };

    // The result of a line typed at the console prompt (js_console_input). WebContent evaluates it and returns the
    // serialized value here; forward it to the window, which shows it under the active tab's console.
    m_view->on_received_js_console_result = [this](JsonValue result) {
        BMessage message(kMsgConsoleResult);
        message.AddString("text", result.serialized().to_byte_string().characters());
        send(message);
    };

    // Theme-color: tint the window chrome with the page's <meta name=theme-color>. Color::Transparent
    // (alpha 0) is the engine's "no theme-color" signal (Document::obtain_theme_color), so it reverts to the
    // system colours.
    m_view->on_theme_color_change = [this](Gfx::Color color) {
        BMessage message(kMsgThemeColor);
        bool has = color.alpha() != 0;
        message.AddBool("has", has);
        if (has) {
            message.AddInt32("r", color.red());
            message.AddInt32("g", color.green());
            message.AddInt32("b", color.blue());
        }
        send(message);
    };

    // External-scheme navigation (mailto:, and any scheme Haiku has a handler for). The engine has already
    // resolved a launcher (Application::resolve_external_url_handler) and calls handler->launch() itself once
    // on_complete(true) runs; this only raises the native confirm dialog and relays the choice. on_complete,
    // which keeps the handler alive, is parked by id until the window answers.
    m_view->on_request_external_url_confirmation = [this](URL::URL const& url, URL::Origin const& initiator_origin, WebView::ExternalURLHandler const& handler, Function<void(bool)> on_complete) {
        auto request_id = m_next_external_url_id++;
        m_pending_external_url_requests.set(request_id, move(on_complete));
        BMessage message(kMsgExternalUrl);
        message.AddUInt64("req", request_id);
        message.AddString("url", url.to_byte_string().characters());
        message.AddString("scheme", ByteString { url.scheme() }.characters());
        auto app_name = handler.application_name();
        message.AddString("app", app_name.is_empty() ? "another application" : app_name.to_byte_string().characters());
        auto initiator = initiator_origin.is_opaque() ? ByteString { "This page" } : initiator_origin.serialize().to_byte_string();
        message.AddString("initiator", initiator.characters());
        send(message);
    };
}

WebView::Menu& Tab::context_menu_for(ContextMenuKind kind)
{
    switch (kind) {
    case ContextMenuKind::Page:
        return m_view->page_context_menu();
    case ContextMenuKind::Link:
        return m_view->link_context_menu();
    case ContextMenuKind::SelectedTextLink:
        return m_view->selected_text_link_context_menu();
    case ContextMenuKind::Image:
        return m_view->image_context_menu();
    case ContextMenuKind::Media:
        return m_view->media_context_menu();
    }
    return m_view->page_context_menu();
}

// The engine owns the five context menus and their actions (LibWebView/ViewImplementation.cpp): on a secondary
// click it fills in the hovered link/image URL, bitmap and action state, then calls Menu::on_activation with the
// widget-space click position -- but only `if (on_activation)`. Setting on_activation is the whole fix (issue #12):
// without it the secondary click reached only JS and no native menu appeared. Menus are a window-thread (BView)
// concern and the actions are Core-thread state, so the tree is serialized into a BMessage here and the window pops
// up a BPopUpMenu; a selection posts back to activate the matching Action on this (Core) thread.
void Tab::install_context_menu(ContextMenuKind kind)
{
    context_menu_for(kind).on_activation = [this, kind](Gfx::IntPoint widget_position) {
        request_context_menu(kind, widget_position);
    };
}

// Pre-order walk of the menu tree. Every Action advances the counter whether visible or not, so the index the
// window sends back resolves to the same Action in activate_menu_level; only visible actions and non-empty submenus
// are emitted for display.
void Tab::serialize_menu_level(WebView::Menu& menu, BMessage& out, i32& counter)
{
    for (auto& item : menu.items()) {
        item.visit(
            [&](NonnullRefPtr<WebView::Action>& action) {
                auto index = counter++;
                if (!action->visible())
                    return;
                BMessage entry;
                entry.AddInt32("kind", 0);
                entry.AddInt32("index", index);
                entry.AddString("label", ByteString { action->text() }.characters());
                entry.AddBool("enabled", action->enabled());
                if (action->is_checkable()) {
                    entry.AddBool("checkable", true);
                    entry.AddBool("checked", action->checked());
                }
                out.AddMessage("item", &entry);
            },
            [&](NonnullRefPtr<WebView::Menu>& submenu) {
                BMessage entry;
                entry.AddInt32("kind", 1);
                entry.AddString("title", ByteString { submenu->title() }.characters());
                serialize_menu_level(*submenu, entry, counter);
                if (submenu->visible())
                    out.AddMessage("item", &entry);
            },
            [&](WebView::Separator) {
                BMessage entry;
                entry.AddInt32("kind", 2);
                out.AddMessage("item", &entry);
            });
    }
}

void Tab::request_context_menu(ContextMenuKind kind, Gfx::IntPoint widget_position)
{
    BMessage request(kMsgShowContextMenu);
    request.AddInt32("kind", static_cast<int32>(kind));
    request.AddInt32("x", widget_position.x());
    request.AddInt32("y", widget_position.y());
    BMessage menu;
    i32 counter = 0;
    serialize_menu_level(context_menu_for(kind), menu, counter);
    request.AddMessage("menu", &menu);
    send(request);
}

bool Tab::activate_menu_level(WebView::Menu& menu, i32 target, i32& counter)
{
    for (auto& item : menu.items()) {
        auto done = item.visit(
            [&](NonnullRefPtr<WebView::Action>& action) {
                if (counter++ != target)
                    return false;
                action->activate();
                return true;
            },
            [&](NonnullRefPtr<WebView::Menu>& submenu) {
                return activate_menu_level(*submenu, target, counter);
            },
            [&](WebView::Separator) { return false; });
        if (done)
            return true;
    }
    return false;
}

void Tab::activate_context_menu_action(ContextMenuKind kind, i32 index)
{
    i32 counter = 0;
    activate_menu_level(context_menu_for(kind), index, counter);
}

void Tab::request_history_menu(i32 direction, float x, float y)
{
    BMessage message(kMsgHistoryMenu);
    message.AddInt32("direction", direction);
    message.AddFloat("x", x);
    message.AddFloat("y", y);
    // -1/+1 only (ViewImplementation.cpp VERIFYs it); clamp defensively so a stray value cannot abort.
    auto const items = m_view->session_history_traversal_menu_items(direction < 0 ? -1 : 1);
    for (auto const& item : items) {
        BMessage entry;
        entry.AddInt32("step", item.step);
        // Title falls back to the URL inside the engine; keep whichever it gave, labelled for the menu.
        auto label = item.title.is_empty() ? item.url : item.title;
        entry.AddString("label", ByteString { label }.characters());
        message.AddMessage("item", &entry);
    }
    send(message);
}

void Tab::traverse_history_to_step(i32 step)
{
    m_view->traverse_the_history_to_step(step);
}

static ByteString clean_tab_label(ByteString const& raw)
{
    // Collapse every run of ASCII space and C0 control bytes to a single space and trim the
    // ends, so a document title can never reach the tab strip as run-together or multi-line
    // text. UTF-8 continuation bytes are all >= 0x80, so multi-byte characters are preserved.
    StringBuilder builder;
    bool pending_space = false;
    for (auto byte : raw.bytes()) {
        if (byte <= ' ') {
            pending_space = !builder.is_empty();
            continue;
        }
        if (pending_space) {
            builder.append(' ');
            pending_space = false;
        }
        builder.append(static_cast<char>(byte));
    }
    return builder.to_byte_string();
}

// The label the chrome actually shows for a tab. about: pages are chrome surfaces whose
// engine-reported title is unreliable -- about:newtab is served as an about:srcdoc document
// whose title runs the scheme together with body/error text (issue #6) -- so the chrome names
// them itself. For real pages it uses the cleaned document title, falling back to a readable
// URL rather than surfacing an empty or raw-garbage label.
ByteString Tab::display_title()
{
    auto url = m_view->url().serialize_for_display();
    if (url.starts_with("about:"sv)) {
        if (url == "about:newtab"sv || url == "about:srcdoc"sv || url == "about:blank"sv)
            return "New Tab";
        if (url == "about:welcome"sv)
            return "Welcome";
        return url;
    }

    auto title = clean_tab_label(m_view->title().to_byte_string());
    if (!title.is_empty())
        return title;

    return url;
}

void Tab::publish_title()
{
    BMessage message(kMsgTabTitle);
    message.AddString("title", display_title().characters());
    send(message);
}

void Tab::publish_url()
{
    BMessage message(kMsgTabUrl);
    message.AddString("url", m_view->url().serialize(URL::ExcludeFragment::No).to_byte_string().characters());
    send(message);
}

void Tab::publish_navigation_state()
{
    BMessage message(kMsgTabNavState);
    message.AddBool("back", m_view->navigate_back_action().enabled());
    message.AddBool("forward", m_view->navigate_forward_action().enabled());
    send(message);
}

void Tab::publish_loading_state()
{
    BMessage message(kMsgTabLoading);
    message.AddBool("loading", m_view->is_loading());
    send(message);
}

// The favicon is a window-thread (BView) concern, so its pixels travel as plain data: normalized to BGRA (Haiku
// B_RGBA32 byte order) row by row into a tight buffer the window turns into a BBitmap. Favicons are tiny, so the
// per-pixel copy is cheap. An empty Optional clears the tab's icon.
void Tab::publish_favicon(Optional<Gfx::Bitmap const&> favicon)
{
    BMessage message(kMsgTabFavicon);
    if (!favicon.has_value()) {
        message.AddBool("has", false);
        send(message);
        return;
    }
    auto const& bitmap = favicon.value();
    auto width = bitmap.width();
    auto height = bitmap.height();
    if (width <= 0 || height <= 0) {
        message.AddBool("has", false);
        send(message);
        return;
    }
    auto row_bytes = static_cast<size_t>(width) * 4;
    Vector<u8> buffer;
    buffer.resize(row_bytes * static_cast<size_t>(height));
    bool swap_rb = bitmap.format() == Gfx::BitmapFormat::RGBA8888 || bitmap.format() == Gfx::BitmapFormat::RGBx8888;
    for (int y = 0; y < height; ++y) {
        auto const* src = bitmap.scanline_u8(y);
        auto* dst = buffer.data() + static_cast<size_t>(y) * row_bytes;
        for (int x = 0; x < width; ++x) {
            if (swap_rb) {
                dst[x * 4 + 0] = src[x * 4 + 2];
                dst[x * 4 + 1] = src[x * 4 + 1];
                dst[x * 4 + 2] = src[x * 4 + 0];
            } else {
                dst[x * 4 + 0] = src[x * 4 + 0];
                dst[x * 4 + 1] = src[x * 4 + 1];
                dst[x * 4 + 2] = src[x * 4 + 2];
            }
            dst[x * 4 + 3] = src[x * 4 + 3];
        }
    }
    message.AddBool("has", true);
    message.AddInt32("w", width);
    message.AddInt32("h", height);
    message.AddData("bits", B_RAW_TYPE, buffer.data(), buffer.size());
    send(message);
}

// The audio indicator: whether the page is currently audible, and whether it is muted. The tab strip shows a
// speaker glyph when either holds and toggles mute on a click (toggle_mute()).
void Tab::publish_audio_state()
{
    BMessage message(kMsgTabAudio);
    message.AddBool("playing", m_view->audio_play_state() == Web::HTML::AudioPlayState::Playing);
    message.AddBool("muted", m_view->page_mute_state() == Web::HTML::MuteState::Muted);
    send(message);
}

void Tab::toggle_mute()
{
    m_view->toggle_page_mute_state();
    publish_audio_state();
}

void Tab::find_in_page(ByteString const& query, bool match_case)
{
    VERIFY(Application::is_core_thread());
    m_view->find_in_page(Utf16String::from_utf8(query.view()),
        match_case ? AK::CaseSensitivity::CaseSensitive : AK::CaseSensitivity::CaseInsensitive);
}

void Tab::find_in_page_next()
{
    VERIFY(Application::is_core_thread());
    m_view->find_in_page_next_match();
}

void Tab::find_in_page_previous()
{
    VERIFY(Application::is_core_thread());
    m_view->find_in_page_previous_match();
}

void Tab::find_in_page_end()
{
    VERIFY(Application::is_core_thread());
    // This engine revision has no dedicated end-find call; an empty query clears the match highlight
    // (LibWeb Page::find_in_page: an empty string takes the clear_selection() path).
    m_view->find_in_page(Utf16String {}, AK::CaseSensitivity::CaseInsensitive);
}

void Tab::publish_find_result(size_t current_match_index, Optional<size_t> const& total_match_count)
{
    BMessage message(kMsgFindResult);
    message.AddBool("has", total_match_count.has_value());
    message.AddInt64("current", static_cast<int64>(current_match_index));
    message.AddInt64("total", total_match_count.has_value() ? static_cast<int64>(total_match_count.value()) : static_cast<int64>(-1));
    send(message);
}

// The crash screen is a window-side overlay (CrashOverlay); the Core side only forwards the state and, when the
// crash screen goes up, the URL the overlay should name. LibWebView keeps crash_overlay_failed_url() valid for
// exactly the lifetime of the crash state.
void Tab::publish_crash_state(bool active)
{
    BMessage message(kMsgTabCrash);
    message.AddBool("active", active);
    if (active)
        message.AddString("url", m_view->crash_overlay_failed_url().to_byte_string().characters());
    send(message);
}

// Unlike resolve_pending_dialog(), this never calls back into the view: the document that opened the dialog is
// gone with its process, so there is nothing to resolve -- it only clears local state and closes the panel.
void Tab::discard_pending_dialog_after_crash()
{
    if (m_pending_dialog == DialogType::None)
        return;
    m_pending_dialog = DialogType::None;
    BMessage dismiss(kMsgDismissDialogs);
    dismiss.AddUInt64("dialog", m_pending_dialog_id);
    send(dismiss);
}

void Tab::publish_chrome_state()
{
    publish_title();
    publish_url();
    publish_navigation_state();
    publish_loading_state();
}

void Tab::navigate_from_user_input(String const& input)
{
    if (input.is_empty())
        return;
    cancel_autocomplete();
    m_view->set_next_history_visit_transition(WebView::HistoryVisitTransition::Omnibox);
    // load_from_user_input already runs sanitize_url with the configured search engine (ViewImplementation.cpp:281-284),
    // so "news.ycombinator.com" becomes https://news.ycombinator.com/ with no Haiku-side parsing.
    m_view->load_from_user_input(input);
    // An external URL (mailto: ...) does not change the page; put the page's URL back (Qt Tab.cpp:1309-1313).
    if (WebView::classify_user_input(input).classification == WebView::UserInputClassification::ExternalURL)
        publish_url();
}

void Tab::go_back()
{
    auto& action = m_view->navigate_back_action();
    if (action.enabled())
        action.activate(); // traverse_the_history_by_delta(-1) (ViewImplementation.cpp:3603-3610)
}

void Tab::go_forward()
{
    auto& action = m_view->navigate_forward_action();
    if (action.enabled())
        action.activate();
}

void Tab::reload_or_stop()
{
    if (m_view->is_loading())
        m_view->stop_loading();
    else
        m_view->reload();
}

// View Source (issue #7, Command+U). The chrome only asks; WebContent syntax-highlights the active document's
// source and the engine opens the result in a new tab itself (ConnectionFromClient::get_source ->
// WebContentPage::did_get_highlighted_source -> Application::open_blank_new_tab()->load_html()). Matches how the
// upstream "View Source" action is wired (LibWebView/Application.cpp: view_source_action -> view->get_source()).
void Tab::view_source()
{
    VERIFY(Application::is_core_thread());
    m_view->get_source();
}

// A line typed at the console prompt. It runs in the top-level document's console REPL; the serialized result
// returns through on_received_js_console_result (wired in install_view_callbacks).
void Tab::js_console_input(String const& source)
{
    VERIFY(Application::is_core_thread());
    m_view->js_console_input(source);
}

void Tab::request_close()
{
    m_suppress_dialogs_until_navigation = true;
    resolve_pending_dialog(false);
    resolve_pending_file_picker();
    resolve_pending_color_picker();
    resolve_pending_external_url_requests();

    if (!m_view->needs_beforeunload_check()) {
        auto close = m_view->prepare_for_immediate_close();
        m_model.definitely_close_tab(m_id, move(close));
        return;
    }
    // First request: let WebContent run beforeunload and shut down cleanly; on_close follows.
    if (!m_already_requested_close) {
        m_already_requested_close = true;
        m_view->request_close();
        return;
    }
    // The user asked twice: respect it.
    m_model.definitely_close_tab(m_id);
}

void Tab::show_dialog(DialogType type, Utf16String const& message, Utf16String const& default_text)
{
    m_pending_dialog = type;
    m_pending_dialog_id = m_next_dialog_id++;
    m_pending_prompt_text = default_text;

    BMessage request(type == DialogType::Alert ? kMsgShowAlert : type == DialogType::Confirm ? kMsgShowConfirm : kMsgShowPrompt);
    request.AddUInt64("dialog", m_pending_dialog_id);
    request.AddString("message", message.to_byte_string().characters());
    request.AddString("origin", m_view->url().serialize_for_display().characters());
    if (type == DialogType::Prompt)
        request.AddString("default", default_text.to_byte_string().characters());
    send(request);
}

// Resolves the pending dialog from the Core side (tab closing, WebDriver) and tells the window to take its panel down.
void Tab::resolve_pending_dialog(bool accepted)
{
    auto type = exchange(m_pending_dialog, DialogType::None);
    switch (type) {
    case DialogType::None:
        return;
    case DialogType::Alert:
        m_view->alert_closed();
        break;
    case DialogType::Confirm:
        m_view->confirm_closed(accepted);
        break;
    case DialogType::Prompt:
        m_view->prompt_closed(accepted ? Optional<Utf16String> { m_pending_prompt_text } : Optional<Utf16String> {});
        break;
    }
    BMessage dismiss(kMsgDismissDialogs);
    dismiss.AddUInt64("dialog", m_pending_dialog_id);
    send(dismiss);
}

void Tab::resolve_pending_color_picker()
{
    if (m_pending_color_picker_id == 0)
        return;
    auto picker_id = m_pending_color_picker_id;
    m_pending_color_picker_id = 0;
    m_view->color_picker_update({}, Web::HTML::ColorPickerUpdateState::Closed);
    BMessage dismiss(kMsgDismissColorPicker);
    dismiss.AddUInt64("picker", picker_id);
    send(dismiss);
}

void Tab::color_picker_changed(u64 picker_id, Gfx::Color color)
{
    if (m_pending_color_picker_id == 0 || picker_id != m_pending_color_picker_id)
        return;
    m_view->color_picker_update(color, Web::HTML::ColorPickerUpdateState::Update);
}

void Tab::color_picker_closed(u64 picker_id, Optional<Gfx::Color> color)
{
    if (m_pending_color_picker_id == 0 || picker_id != m_pending_color_picker_id)
        return;
    m_pending_color_picker_id = 0;
    m_view->color_picker_update(color, Web::HTML::ColorPickerUpdateState::Closed);
}

void Tab::alert_closed(u64 dialog_id)
{
    if (m_pending_dialog != DialogType::Alert || dialog_id != m_pending_dialog_id)
        return;
    m_pending_dialog = DialogType::None;
    m_view->alert_closed();
}

void Tab::confirm_closed(u64 dialog_id, bool accepted)
{
    if (m_pending_dialog != DialogType::Confirm || dialog_id != m_pending_dialog_id)
        return;
    m_pending_dialog = DialogType::None;
    m_view->confirm_closed(accepted);
}

void Tab::prompt_closed(u64 dialog_id, Optional<String> text)
{
    if (m_pending_dialog != DialogType::Prompt || dialog_id != m_pending_dialog_id)
        return;
    m_pending_dialog = DialogType::None;
    if (text.has_value())
        m_view->prompt_closed(Utf16String::from_utf8(text->bytes_as_string_view()));
    else
        m_view->prompt_closed({});
}

// A file input was clicked. Flatten the accept filter for the window and ask it to raise a BFilePanel; the
// window answers through file_picker_closed(). The three FileFilter::FileType values (Audio=0, Image=1,
// Video=2) travel as "cat" indices, concrete MIME types as "mime", extensions as "ext".
void Tab::request_file_picker(Web::HTML::FileFilter const& accepted_file_types, Web::HTML::AllowMultipleFiles allow_multiple)
{
    m_file_picker_pending = true;
    m_file_picker_id = m_next_file_picker_id++;

    BMessage request(kMsgShowFilePicker);
    request.AddUInt64("picker", m_file_picker_id);
    request.AddBool("multiple", allow_multiple == Web::HTML::AllowMultipleFiles::Yes);
    for (auto const& filter : accepted_file_types.filters) {
        filter.visit(
            [&](Web::HTML::FileFilter::FileType type) { request.AddInt32("cat", static_cast<int32>(type)); },
            [&](Web::HTML::FileFilter::MimeType const& mime) { request.AddString("mime", mime.value.to_byte_string().characters()); },
            [&](Web::HTML::FileFilter::Extension const& extension) { request.AddString("ext", extension.value.to_byte_string().characters()); });
    }
    send(request);
}

// Reply from the window's BFilePanel (via post_to_tab). A stale id -- the picker was already resolved by a tab
// close -- is ignored. An empty path list (cancel) still resolves the view, unblocking the page.
void Tab::file_picker_closed(u64 picker_id, Vector<ByteString> paths)
{
    if (!m_file_picker_pending || picker_id != m_file_picker_id)
        return;
    m_file_picker_pending = false;

    Vector<Web::HTML::SelectedFile> selected_files;
    for (auto const& path : paths) {
        if (auto file = WebView::create_selected_file(path); !file.is_error())
            selected_files.append(file.release_value());
    }
    m_view->file_picker_closed(move(selected_files));
}

// The tab is closing with a picker still open: resolve the view so WebContent is not left blocked, then tell
// the window to take the panel down.
void Tab::resolve_pending_file_picker()
{
    if (!m_file_picker_pending)
        return;
    auto picker_id = m_file_picker_id;
    m_file_picker_pending = false;
    m_view->file_picker_closed({});
    BMessage dismiss(kMsgDismissFilePicker);
    dismiss.AddUInt64("picker", picker_id);
    send(dismiss);
}

// Flatten the engine's Vector<SelectItem> (options, option groups, separators) into parallel BMessage fields the
// window thread can turn into BMenuItems without seeing a single LibWeb type, then hand it over. content_position
// arrives in device pixels, which this UI maps 1:1 onto PageView coordinates (PageView::enqueue_mouse_event feeds
// BView points straight to the engine as device pixels), so the window can convert it with ConvertToScreen().
void Tab::request_select_dropdown(Gfx::IntPoint content_position, i32 minimum_width, Vector<Web::HTML::SelectItem> items)
{
    BMessage request(kMsgShowSelectDropdown);
    request.AddInt32("x", content_position.x());
    request.AddInt32("y", content_position.y());
    request.AddInt32("min_width", minimum_width);

    // kind: 0 option, 1 grouped option (indented), 2 group heading (disabled), 3 separator.
    auto add_option = [&request](Web::HTML::SelectItemOption const& option, bool grouped) {
        request.AddInt32("kind", grouped ? 1 : 0);
        request.AddString("label", option.label.to_byte_string().characters());
        request.AddInt32("opt_id", static_cast<int32>(option.id));
        request.AddBool("selected", option.selected);
        request.AddBool("disabled", option.disabled);
    };

    int32 count = 0;
    for (auto const& item : items) {
        if (item.has<Web::HTML::SelectItemOptionGroup>()) {
            auto const& group = item.get<Web::HTML::SelectItemOptionGroup>();
            request.AddInt32("kind", 2);
            request.AddString("label", group.label.to_byte_string().characters());
            request.AddInt32("opt_id", -1);
            request.AddBool("selected", false);
            request.AddBool("disabled", true);
            ++count;
            for (auto const& option : group.items) {
                add_option(option, true);
                ++count;
            }
        } else if (item.has<Web::HTML::SelectItemOption>()) {
            add_option(item.get<Web::HTML::SelectItemOption>(), false);
            ++count;
        } else {
            request.AddInt32("kind", 3);
            request.AddString("label", "");
            request.AddInt32("opt_id", -1);
            request.AddBool("selected", false);
            request.AddBool("disabled", true);
            ++count;
        }
    }
    request.AddInt32("count", count);
    send(request);
}

void Tab::select_dropdown_closed(Optional<u32> selected_id)
{
    m_view->select_dropdown_closed(selected_id);
}

// Omnibox autocomplete (issue #7). WebView::Autocomplete fuses local history/bookmark matches with the configured
// search engine's remote suggestions and delivers them through one callback; it lives on the Core thread like the
// view. The window hands a monotonically increasing token with every keystroke and the result carries it back, so
// a late delivery for text the user has moved past is dropped on both sides.
void Tab::query_autocomplete(u64 token, String query)
{
    VERIFY(Application::is_core_thread());
    m_autocomplete_token = token;

    if (!m_autocomplete) {
        m_autocomplete = new WebView::Autocomplete(WebView::IsPrivate::No);
        m_autocomplete->on_autocomplete_query_complete = [this](WebView::AutocompleteQueryID id, Vector<WebView::AutocompleteSuggestion> suggestions, WebView::AutocompleteResultKind kind) {
            if (id != m_autocomplete_token)
                return;
            publish_autocomplete(id, suggestions, kind == WebView::AutocompleteResultKind::Final);
        };
    }

    if (query.bytes_as_string_view().trim_whitespace().is_empty()) {
        m_autocomplete->cancel_pending_query();
        BMessage message(kMsgOmniSuggestions);
        message.AddUInt64("token", token);
        message.AddBool("final", true);
        send(message);
        return;
    }

    m_autocomplete->query_autocomplete_engine(token, move(query), WebView::default_autocomplete_suggestion_limit);
}

void Tab::cancel_autocomplete()
{
    m_autocomplete_token = 0;
    if (m_autocomplete)
        m_autocomplete->cancel_pending_query();
}

void Tab::publish_autocomplete(u64 token, Vector<WebView::AutocompleteSuggestion> const& suggestions, bool final)
{
    BMessage message(kMsgOmniSuggestions);
    message.AddUInt64("token", token);
    message.AddBool("final", final);
    for (auto const& suggestion : suggestions) {
        auto navigate_text = suggestion.text.to_byte_string();
        ByteString display = suggestion.source == WebView::AutocompleteSuggestionSource::Search
            ? suggestion.text.to_byte_string()
            : WebView::autocomplete_suggestion_display_text(suggestion).to_byte_string();
        ByteString subtitle;
        if (suggestion.subtitle.has_value())
            subtitle = suggestion.subtitle->to_byte_string();
        else if (suggestion.title.has_value() && suggestion.source != WebView::AutocompleteSuggestionSource::Search)
            subtitle = suggestion.title->to_byte_string();
        message.AddString("nav", navigate_text.characters());
        message.AddString("disp", display.characters());
        message.AddString("sub", subtitle.characters());
        message.AddInt32("src", static_cast<int32>(suggestion.source));
    }
    send(message);
}

void Tab::external_url_confirmation_closed(u64 request_id, bool accepted)
{
    auto callback = m_pending_external_url_requests.take(request_id);
    if (callback.has_value())
        callback.value()(accepted);
}

// The tab is closing with a confirm dialog still open: decline every pending request so the engine is not
// left waiting (and the handler each callback keeps alive is released).
void Tab::resolve_pending_external_url_requests()
{
    for (auto& entry : m_pending_external_url_requests)
        entry.value(false);
    m_pending_external_url_requests.clear();
}

}

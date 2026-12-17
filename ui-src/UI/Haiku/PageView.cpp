/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <LibWebCommon/Clipboard/SystemClipboard.h>
#include <LibWebView/ViewImplementation.h>
#include <UI/Haiku/Application.h>
#include <UI/Haiku/KeyMapping.h>
#include <UI/Haiku/Messages.h>
#include <UI/Haiku/PageView.h>
#include <UI/Haiku/WebViewBridge.h>

#include <Autolock.h>
#include <String.h>
#include <Window.h>

namespace Ladybird {

PageView::PageView(u64 tab_id, u64 view_id, NonnullRefPtr<PresentSurface> surface)
    : BView("web page", B_WILL_DRAW | B_FRAME_EVENTS | B_NAVIGABLE)
    , m_tab_id(tab_id)
    , m_view_id(view_id)
    , m_surface(move(surface))
{
    SetExplicitMinSize(BSize(100, 100));
}

PageView::~PageView()
{
    delete m_cursor;
}

// [W] -> [C]. Captures the view id, never `this` or a LibWebView pointer.
void PageView::post_to_bridge(Function<void(WebViewBridge&)> task)
{
    Application::post_to_core([view_id = m_view_id, task = move(task)]() mutable {
        auto view = WebView::ViewImplementation::find_view_by_id(view_id);
        if (!view.has_value())
            return; // the tab closed while this was in flight
        task(static_cast<WebViewBridge&>(*view));
    });
}

// ---- Attachment, geometry, focus ------------------------------------------------------------------------------

void PageView::AttachedToWindow()
{
    BView::AttachedToWindow();
    SetViewColor(B_TRANSPARENT_COLOR); // Draw() paints every pixel; skip app_server's erase
    {
        BAutolock locker(m_surface->lock);
        m_surface->page_view = BMessenger(this);
    }
    m_surface->frame_message_pending = false;
    Invalidate();
    push_viewport();
    push_focus();
}

void PageView::DetachedFromWindow()
{
    {
        BAutolock locker(m_surface->lock);
        m_surface->page_view = BMessenger();
    }
    BView::DetachedFromWindow();
}

// BCardLayout shows the selected tab's view; a hidden view may have missed FrameResized while hidden, so the
// viewport is re-sent whenever the view becomes visible.
void PageView::Show()
{
    BView::Show();
    push_viewport();
    Invalidate();
}

// Haiku rects are inclusive, so the pixel size is width + 1.
void PageView::FrameResized(float width, float height)
{
    BView::FrameResized(width, height);
    Gfx::IntSize size { static_cast<int>(width) + 1, static_cast<int>(height) + 1 };
    post_to_bridge([size](WebViewBridge& view) { view.set_viewport_from_window(size); });
}

void PageView::push_viewport()
{
    auto bounds = Bounds();
    FrameResized(bounds.Width(), bounds.Height());
}

void PageView::push_focus()
{
    auto focused = Window() && !IsHidden() && IsFocus() && Window()->IsActive();
    post_to_bridge([focused](WebViewBridge& view) { view.set_has_system_focus(focused); });
}

void PageView::MakeFocus(bool focus)
{
    BView::MakeFocus(focus);
    push_focus();
}

void PageView::WindowActivated(bool active)
{
    BView::WindowActivated(active);
    if (!active)
        m_pressed_keys.clear(); // releases happen elsewhere; the next press must not count as a repeat
    push_focus();
}

// ---- Drawing --------------------------------------------------------------------------------------------------

// Holding the surface lock across DrawBitmap is the point: DrawBitmap is DrawBitmapAsync + Sync()
// (src/kits/interface/View.cpp:3126-3143), so once it returns app_server has finished reading the pixels and the
// Core thread may overwrite them.
void PageView::Draw(BRect update_rect)
{
    BAutolock locker(m_surface->lock);
    SetHighColor(m_surface->background);
    if (!m_surface->bitmap) {
        FillRect(update_rect);
        return;
    }
    BRect frame_rect = m_surface->bitmap->Bounds();
    BRect source = update_rect & frame_rect;
    if (source.IsValid()) {
        SetDrawingMode(B_OP_COPY);
        DrawBitmap(m_surface->bitmap, source, source);
    }
    // Whatever the frame does not cover (mid-resize) gets the page background, as Qt's paintEvent does
    // (UI/Qt/WebContentView.cpp:903-910).
    if (update_rect.right > frame_rect.right)
        FillRect(BRect(frame_rect.right + 1, update_rect.top, update_rect.right, update_rect.bottom));
    if (update_rect.bottom > frame_rect.bottom)
        FillRect(BRect(update_rect.left, frame_rect.bottom + 1, min(update_rect.right, frame_rect.right), update_rect.bottom));
    draw_hover_bubble(update_rect);
}

// ---- Link-hover URL preview ------------------------------------------------------------------------------------

// The bubble frame: a run along the bottom-left, as wide as the (middle-truncated) URL up to 75% of the view.
BRect PageView::hover_bubble_frame() const
{
    if (m_hover_url.IsEmpty())
        return BRect();
    font_height metrics;
    GetFontHeight(&metrics);
    float const pad = 5;
    float const text_height = ceilf(metrics.ascent + metrics.descent);
    float const max_width = max(60.0f, floorf(Bounds().Width() * 0.75f));
    BString shown(m_hover_url);
    TruncateString(&shown, B_TRUNCATE_MIDDLE, max_width - 2 * pad);
    float const width = min(ceilf(StringWidth(shown.String())) + 2 * pad, Bounds().Width());
    float const height = text_height + 2 * pad;
    float const bottom = Bounds().bottom;
    return BRect(0, bottom - height + 1, width, bottom);
}

void PageView::set_hover_url(char const* url)
{
    BString next(url != nullptr ? url : "");
    if (next == m_hover_url)
        return;
    BRect previous = m_hover_bubble_rect;
    m_hover_url = next;
    m_hover_bubble_rect = hover_bubble_frame();
    BRect dirty = previous;
    if (m_hover_bubble_rect.IsValid())
        dirty = dirty.IsValid() ? (dirty | m_hover_bubble_rect) : m_hover_bubble_rect;
    if (dirty.IsValid())
        Invalidate(dirty);
}

// Painted over the page bitmap at the end of Draw(); it is pixels on this BView, not a child view, so it never
// intercepts the mouse (a child would, and Haiku has no click-through flag). Tooltip colours keep it legible.
void PageView::draw_hover_bubble(BRect update_rect)
{
    if (m_hover_url.IsEmpty())
        return;
    BRect frame = hover_bubble_frame();
    m_hover_bubble_rect = frame;
    if (!frame.IsValid() || !update_rect.Intersects(frame))
        return;
    font_height metrics;
    GetFontHeight(&metrics);
    float const pad = 5;
    BString shown(m_hover_url);
    TruncateString(&shown, B_TRUNCATE_MIDDLE, frame.Width() - 2 * pad);
    rgb_color background = ui_color(B_TOOL_TIP_BACKGROUND_COLOR);
    rgb_color text = ui_color(B_TOOL_TIP_TEXT_COLOR);
    PushState();
    SetDrawingMode(B_OP_COPY);
    SetHighColor(background);
    FillRect(frame);
    SetHighColor(tint_color(background, B_DARKEN_2_TINT));
    StrokeRect(frame);
    SetHighColor(text);
    SetLowColor(background);
    DrawString(shown.String(), BPoint(frame.left + pad, frame.bottom - pad - metrics.descent));
    PopState();
}

// ---- Mouse ----------------------------------------------------------------------------------------------------

// Builds the plain-data event here (InputEvent.h:73-104 has no Core state) and hands it to the Core thread.
void PageView::enqueue_mouse_event(Web::MouseEvent::Type type, BPoint where, Web::UIEvents::MouseButton button, uint32 haiku_buttons,
    uint32 haiku_modifiers, int32 clicks, double wheel_delta_x, double wheel_delta_y)
{
    BPoint screen = ConvertToScreen(where);
    // Upstream 2026.51.1 inserted wheel_tick_120ths_x/y (the legacy wheelDelta unit) before wheel_delta_precision in
    // MouseEvent, so the old positional init now mis-binds. Use designated initializers and leave the many new
    // trailing fields (pointer_data, wheel_gesture_mark, locked_pointer_movement, ...) at their defaults. Scrolling
    // keys off wheel_delta_* (EventHandler::handle_mousewheel); the 120ths only feed JS wheelDelta, computed here from
    // the pixel delta as upstream does (one 120-px notch -> 120 120ths = one tick).
    Web::MouseEvent event {
        .type = type,
        .position = Web::DevicePixelPoint { static_cast<int>(where.x), static_cast<int>(where.y) },
        .screen_position = Web::DevicePixelPoint { static_cast<int>(screen.x), static_cast<int>(screen.y) },
        .button = button,
        .buttons = web_buttons_from_haiku(haiku_buttons),
        .modifiers = web_modifiers_from_haiku(haiku_modifiers),
        .wheel_delta_x = wheel_delta_x,
        .wheel_delta_y = wheel_delta_y,
        .wheel_tick_120ths_x = Web::wheel_tick_120ths_from_pixel_delta(wheel_delta_x, Web::WheelDeltaPrecision::Discrete),
        .wheel_tick_120ths_y = Web::wheel_tick_120ths_from_pixel_delta(wheel_delta_y, Web::WheelDeltaPrecision::Discrete),
        .wheel_delta_precision = Web::WheelDeltaPrecision::Discrete,
        .scroll_gesture_phase = Web::ScrollGesturePhase::None,
        .click_count = clicks,
    };
    post_to_bridge([event = move(event)](WebViewBridge& view) mutable {
        auto type = event.type;
        auto button = event.button;
        view.enqueue_input_event(move(event));
        // The side buttons navigate history, as Qt does.
        if (type == Web::MouseEvent::Type::MouseUp && button == Web::UIEvents::MouseButton::Backward)
            view.traverse_the_history_by_delta(-1);
        else if (type == Web::MouseEvent::Type::MouseUp && button == Web::UIEvents::MouseButton::Forward)
            view.traverse_the_history_by_delta(1);
    });
}

void PageView::MouseDown(BPoint where)
{
    MakeFocus(true);
    // Keep receiving moves and the release while a button is held, even outside the view (text selection,
    // scrollbar drags). Valid until all buttons are released (headers/os/interface/View.h:601).
    SetMouseEventMask(B_POINTER_EVENTS, B_NO_POINTER_HISTORY);

    auto const* message = Window()->CurrentMessage();
    int32 buttons = 0;
    int32 clicks = 1;
    int32 modifier_state = static_cast<int32>(modifiers());
    if (message) {
        message->FindInt32("buttons", &buttons);
        message->FindInt32("clicks", &clicks); // only present if the remote client sent it (RemoteEventStream.cpp:152-156)
        message->FindInt32("modifiers", &modifier_state);
    }
    auto pressed = static_cast<uint32>(buttons) & ~m_last_buttons;
    m_last_buttons = static_cast<uint32>(buttons);
    m_last_mouse_position = where;

    auto button = web_button_from_changed_bits(pressed);
    if (button == Web::UIEvents::MouseButton::None)
        return; // LibWeb asserts on button-less down/up (Qt guards the same way, cpp:1751-1755)
    enqueue_mouse_event(Web::MouseEvent::Type::MouseDown, where, button, m_last_buttons, static_cast<uint32>(modifier_state), clicks);
}

void PageView::MouseUp(BPoint where)
{
    auto const* message = Window()->CurrentMessage();
    int32 buttons = 0; // buttons still held after this release
    int32 modifier_state = static_cast<int32>(modifiers());
    if (message) {
        message->FindInt32("buttons", &buttons);
        message->FindInt32("modifiers", &modifier_state);
    }
    auto released = m_last_buttons & ~static_cast<uint32>(buttons);
    m_last_buttons = static_cast<uint32>(buttons);
    m_last_mouse_position = where;

    auto button = web_button_from_changed_bits(released);
    if (button == Web::UIEvents::MouseButton::None)
        return;
    enqueue_mouse_event(Web::MouseEvent::Type::MouseUp, where, button, m_last_buttons, static_cast<uint32>(modifier_state), 1);
}

void PageView::MouseMoved(BPoint where, uint32 transit, BMessage const*)
{
    m_last_mouse_position = where;
    if (transit == B_EXITED_VIEW) {
        enqueue_mouse_event(Web::MouseEvent::Type::MouseLeave, where, Web::UIEvents::MouseButton::None, m_last_buttons, modifiers(), 0);
        return;
    }
    auto const* message = Window()->CurrentMessage();
    int32 buttons = static_cast<int32>(m_last_buttons);
    if (message)
        message->FindInt32("buttons", &buttons);
    enqueue_mouse_event(Web::MouseEvent::Type::MouseMove, where, Web::UIEvents::MouseButton::None, static_cast<uint32>(buttons), modifiers(), 0);
}

// ---- Keyboard -------------------------------------------------------------------------------------------------

void PageView::enqueue_key_event(Web::KeyEvent::Type type, char const* bytes, int32 num_bytes)
{
    auto const* message = Window()->CurrentMessage();
    if (!message)
        return;
    int32 key = -1;
    int32 raw_char = 0;
    int32 modifier_state = static_cast<int32>(modifiers());
    int32 repeat_count = 0;
    message->FindInt32("key", &key);           // optional on the remote-desktop path (RemoteEventStream.cpp:203-205)
    message->FindInt32("raw_char", &raw_char); // likewise (:199-201)
    message->FindInt32("modifiers", &modifier_state);
    bool repeat = message->FindInt32("be:key_repeat", &repeat_count) == B_OK && repeat_count > 0;

    // The remote stream carries no be:key_repeat, so a second KeyDown for a key still held is the repeat.
    if (key > 0) {
        auto index = m_pressed_keys.find_first_index(key);
        if (type == Web::KeyEvent::Type::KeyDown) {
            repeat = repeat || index.has_value();
            if (!index.has_value())
                m_pressed_keys.append(key);
        } else if (index.has_value()) {
            m_pressed_keys.remove(*index);
        }
    }

    auto mapped = map_key_event(type == Web::KeyEvent::Type::KeyDown, key, raw_char, static_cast<uint32>(modifier_state), bytes, num_bytes);
    Web::KeyEvent event { type, mapped.key, mapped.modifiers, mapped.code_point, repeat, mapped.should_insert_text, make<KeyData>(*message) };
    post_to_bridge([event = move(event)](WebViewBridge& view) mutable {
        // Escape stops a load in progress, as Qt does (cpp:601-605).
        if (event.type == Web::KeyEvent::Type::KeyDown && event.key == Web::UIEvents::Key_Escape
            && event.modifiers == Web::UIEvents::Mod_None && view.is_loading()) {
            view.stop_loading();
            return;
        }
        view.enqueue_input_event(move(event));
    });
}

void PageView::KeyDown(char const* bytes, int32 num_bytes)
{
    enqueue_key_event(Web::KeyEvent::Type::KeyDown, bytes, num_bytes);
}

void PageView::KeyUp(char const* bytes, int32 num_bytes)
{
    enqueue_key_event(Web::KeyEvent::Type::KeyUp, bytes, num_bytes);
}

// Haiku sends no B_KEY_DOWN for a bare modifier; the web keydown/keyup are synthesized from the bit difference.
void PageView::enqueue_modifier_key_events(uint32 old_modifiers, uint32 new_modifiers)
{
    using namespace Web::UIEvents;
    static constexpr struct {
        uint32 bit;
        KeyCode key;
        bool is_lock;
    } modifier_keys[] = {
        { B_LEFT_SHIFT_KEY, Key_LeftShift, false },
        { B_RIGHT_SHIFT_KEY, Key_RightShift, false },
        { B_LEFT_CONTROL_KEY, Key_LeftControl, false },
        { B_RIGHT_CONTROL_KEY, Key_RightControl, false },
        { B_LEFT_COMMAND_KEY, Key_LeftAlt, false },
        { B_RIGHT_COMMAND_KEY, Key_RightAlt, false },
        { B_LEFT_OPTION_KEY, Key_LeftSuper, false },
        { B_RIGHT_OPTION_KEY, Key_AltGr, false },
        { B_CAPS_LOCK, Key_CapsLock, true },
        { B_NUM_LOCK, Key_NumLock, true },
        { B_SCROLL_LOCK, Key_ScrollLock, true },
    };
    for (auto const& modifier_key : modifier_keys) {
        auto was_down = (old_modifiers & modifier_key.bit) != 0;
        auto is_down = (new_modifiers & modifier_key.bit) != 0;
        if (was_down == is_down)
            continue;
        auto emit = [&](Web::KeyEvent::Type type) {
            Web::KeyEvent event { type, modifier_key.key, web_modifiers_from_haiku(new_modifiers), 0, false, false, nullptr };
            post_to_bridge([event = move(event)](WebViewBridge& view) mutable { view.enqueue_input_event(move(event)); });
        };
        // A lock key toggles its bit once per press: report each toggle as a press and a release.
        if (modifier_key.is_lock) {
            emit(Web::KeyEvent::Type::KeyDown);
            emit(Web::KeyEvent::Type::KeyUp);
        } else {
            emit(is_down ? Web::KeyEvent::Type::KeyDown : Web::KeyEvent::Type::KeyUp);
        }
    }
}

// Keys without a character in the keymap (Menu, NumLock) arrive as B_UNMAPPED_KEY_DOWN/UP (Window.cpp:3298-3304).
void PageView::enqueue_unmapped_key_event(Web::KeyEvent::Type type, BMessage const& message)
{
    int32 key = -1;
    int32 modifier_state = 0;
    if (message.FindInt32("key", &key) != B_OK)
        return;
    message.FindInt32("modifiers", &modifier_state);
    auto mapped = key_for_haiku_key_code(key);
    if (mapped.key == Web::UIEvents::Key_Invalid)
        return; // modifiers are covered by B_MODIFIERS_CHANGED
    auto web_modifiers = web_modifiers_from_haiku(static_cast<uint32>(modifier_state));
    if (mapped.is_keypad)
        web_modifiers |= Web::UIEvents::Mod_Keypad;
    Web::KeyEvent event { type, mapped.key, web_modifiers, 0, false, false, make<KeyData>(message) };
    post_to_bridge([event = move(event)](WebViewBridge& view) mutable { view.enqueue_input_event(move(event)); });
}

// ---- Messages -------------------------------------------------------------------------------------------------

void PageView::MessageReceived(BMessage* message)
{
    switch (message->what) {
    case kMsgFrameReady: {
        BRect dirty;
        {
            BAutolock locker(m_surface->lock);
            m_surface->frame_message_pending = false;
            auto damage = m_surface->damage;
            m_surface->damage = {};
            if (damage.is_empty())
                return;
            dirty = BRect(damage.left(), damage.top(), damage.right() - 1, damage.bottom() - 1);
        }
        Invalidate(dirty);
        return;
    }
    case kMsgCursorChanged: {
        BCursor* cursor;
        {
            BAutolock locker(m_surface->lock);
            cursor = m_surface->pending_cursor;
            m_surface->pending_cursor = nullptr;
        }
        if (!cursor)
            return;
        SetViewCursor(cursor, true);
        delete m_cursor; // app_server keeps its own copy once set
        m_cursor = cursor;
        return;
    }
    case kMsgUnhandledKey: {
        // The message is the original B_KEY_DOWN with only `what` changed, so CurrentMessage() carries the top-level
        // "bytes" and "modifiers" BWindow's Tab navigation reads. BView::KeyDown is called directly, not through
        // BView::MessageReceived, so the key is not re-dispatched to this view's KeyDown() and cannot loop.
        char const* bytes = nullptr;
        if (message->FindString("bytes", &bytes) == B_OK)
            BView::KeyDown(bytes, static_cast<int32>(strlen(bytes))); // Tab navigation (src/kits/interface/View.cpp:1323-1330)
        return;
    }
    case B_MOUSE_WHEEL_CHANGED: {
        float delta_x = 0;
        float delta_y = 0;
        message->FindFloat("be:wheel_delta_x", &delta_x);
        message->FindFloat("be:wheel_delta_y", &delta_y);
        auto modifier_state = modifiers();
        if (modifier_state & B_CONTROL_KEY) {
            // Ctrl+wheel zooms, as in Qt (cpp:728-731).
            post_to_bridge([delta_y](WebViewBridge& view) { delta_y < 0 ? view.zoom_in() : view.zoom_out(); });
            return;
        }
        // No position in the message (RemoteEventStream.cpp:163-170): use the last pointer position. Haiku and the web
        // agree that positive Y scrolls down (View.cpp:6946-6948; Qt negates Qt's opposite sign, cpp:330-331). One notch
        // is 120 px, Qt's scale (cpp:327-338).
        static constexpr double pixels_per_notch = 120;
        enqueue_mouse_event(Web::MouseEvent::Type::MouseWheel, m_last_mouse_position, Web::UIEvents::MouseButton::None,
            m_last_buttons, modifier_state, 0, delta_x * pixels_per_notch, delta_y * pixels_per_notch);
        return;
    }
    case B_MODIFIERS_CHANGED: {
        int32 old_modifiers = static_cast<int32>(m_last_modifiers);
        int32 new_modifiers = 0;
        message->FindInt32("be:old_modifiers", &old_modifiers);
        message->FindInt32("modifiers", &new_modifiers);
        m_last_modifiers = static_cast<uint32>(new_modifiers);
        enqueue_modifier_key_events(static_cast<uint32>(old_modifiers), m_last_modifiers);
        return;
    }
    case B_UNMAPPED_KEY_DOWN:
        enqueue_unmapped_key_event(Web::KeyEvent::Type::KeyDown, *message);
        return;
    case B_UNMAPPED_KEY_UP:
        enqueue_unmapped_key_event(Web::KeyEvent::Type::KeyUp, *message);
        return;
    // BWindow's built-in Command+C/X/V/A shortcuts target the focus view (src/kits/interface/Window.cpp:2834-2837).
    // Upstream 2026.51.1 removed the selected_text()/cut_selected_text() promise-plus-manual-write path: copy_selection()
    // and cut_selection() now drive the engine, which writes the system clipboard through Application::insert_clipboard_item()
    // (overridden in UI/Haiku/Application.cpp to drive BClipboard). paste_from_clipboard() now takes a PasteMode.
    case B_COPY:
        post_to_bridge([](WebViewBridge& view) { view.copy_selection(); });
        return;
    case B_CUT:
        post_to_bridge([](WebViewBridge& view) { view.cut_selection(); });
        return;
    case B_PASTE:
        post_to_bridge([](WebViewBridge& view) { view.paste_from_clipboard(Web::Clipboard::PasteMode::AllMimeTypes); });
        return;
    case B_SELECT_ALL:
        post_to_bridge([](WebViewBridge& view) { view.select_all(); });
        return;
    case kMsgLinkHover:
        set_hover_url(message->GetString("url", ""));
        return;
    case kMsgLinkUnhover:
        set_hover_url(nullptr);
        return;
    case kMsgTooltipShow: {
        char const* text = message->GetString("text", "");
        if (text != nullptr && text[0] != '\0') {
            SetToolTip(text);
            if (auto* tip = ToolTip())
                ShowToolTip(tip);
        }
        return;
    }
    case kMsgTooltipHide:
        HideToolTip();
        SetToolTip(static_cast<BToolTip*>(nullptr));
        return;
    default:
        BView::MessageReceived(message);
    }
}

}

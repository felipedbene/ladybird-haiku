/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <AK/LexicalPath.h>
#include <LibCore/EventLoop.h>
#include <LibGfx/Bitmap.h>
#include <LibGfx/Palette.h>
#include <LibGfx/SharedImageBuffer.h>
#include <LibGfx/SystemTheme.h>
#include <LibWebCommon/WebView/Utilities.h>
#include <LibURL/URL.h>
#include <LibWebView/WebContentPage.h>
#include <UI/Haiku/Application.h>
#include <UI/Haiku/Messages.h>
#include <UI/Haiku/WebViewBridge.h>

#include <Autolock.h>
#include <InterfaceDefs.h>
#include <Screen.h>

namespace Ladybird {

static Gfx::Color to_gfx_color(rgb_color color)
{
    return Gfx::Color(color.red, color.green, color.blue, color.alpha);
}

static rgb_color to_rgb_color(Gfx::Color color)
{
    return { color.red(), color.green(), color.blue(), 255 };
}

static bool system_prefers_dark()
{
    return ui_color(B_DOCUMENT_BACKGROUND_COLOR).IsDark();
}

// The base theme is the same Default/Dark.ini headless-shot already loads on Haiku (Application.cpp:2047-2048),
// with the colours a Haiku user expects carried over from the interface settings, as Qt does from its palette
// (UI/Qt/WebContentView.cpp:1388-1420).
static Core::AnonymousBuffer make_system_theme()
{
    auto dark = system_prefers_dark();
    auto theme_path = LexicalPath::join(WebView::s_ladybird_resource_root, "themes"sv, dark ? "Dark.ini"sv : "Default.ini"sv);
    auto theme = MUST(Gfx::load_system_theme(theme_path.string()));
    Gfx::Palette palette(Gfx::PaletteImpl::create_with_anonymous_buffer(theme));
    palette.set_color(Gfx::ColorRole::Link, to_gfx_color(ui_color(B_LINK_TEXT_COLOR)));
    palette.set_color(Gfx::ColorRole::VisitedLink, to_gfx_color(ui_color(B_LINK_VISITED_COLOR)));
    palette.set_color(Gfx::ColorRole::Selection, to_gfx_color(ui_color(B_LIST_SELECTED_BACKGROUND_COLOR)));
    palette.set_flag(Gfx::FlagRole::IsDark, dark);
    return theme;
}

NonnullOwnPtr<WebViewBridge> WebViewBridge::create(Gfx::IntSize initial_viewport, WebView::IsPrivate is_private, Optional<WebView::CanonicalTraversable&> traversable)
{
    VERIFY(Application::is_core_thread());
    auto view = adopt_own(*new WebViewBridge(initial_viewport, is_private));
    // After construction, so the virtual hooks initialize_tab reaches are this class's (as HeadlessWebView::create).
    // The base ctor already picked m_session from is_private; initialize_tab VERIFYs the page client's privacy
    // matches (ViewImplementation.cpp:2202), so an adopted private traversable must arrive on a private view.
    view->initialize_tab(Web::HTML::VisibilityState::Hidden, traversable);
    return view;
}

WebViewBridge::WebViewBridge(Gfx::IntSize initial_viewport, WebView::IsPrivate is_private)
    : WebView::ViewImplementation(is_private)
    , m_surface(adopt_ref(*new PresentSurface))
    , m_viewport_size(initial_viewport)
{
    // Haiku's app_server has no logical/physical pixel split: BView coordinates are device pixels, and text
    // scaling is the zoom level's job. The ratio is therefore exactly 1.
    m_device_pixel_ratio = 1.0;
    set_page_background_color_to_system_canvas(system_prefers_dark());

    on_ready_to_paint = [this] { present_front_bitmap(); };
    on_page_background_color_change = [this](Gfx::Color color) {
        {
            BAutolock locker(m_surface->lock);
            m_surface->background = to_rgb_color(color);
        }
        m_present_needs_full_copy = true;
        post_frame_ready();
    };
    on_cursor_change = [this](Gfx::Cursor const& cursor) { update_cursor(cursor); };
    on_finish_handling_key_event = [this](Web::KeyEvent const& event) { finish_handling_key_event(event); };

    // Link-hover URL preview (bottom-left bubble) and tooltips. The ByteString payload is built here on the
    // Core thread; the window thread only renders it. Sent to this view's PageView through the surface messenger.
    on_link_hover = [this](URL::URL const& url) {
        BMessage message(kMsgLinkHover);
        message.AddString("url", url.to_byte_string().characters());
        auto messenger = m_surface->messenger();
        if (messenger.IsValid())
            messenger.SendMessage(&message);
    };
    on_link_unhover = [this] {
        auto messenger = m_surface->messenger();
        if (messenger.IsValid())
            messenger.SendMessage(kMsgLinkUnhover);
    };
    // Native tooltips for title= attributes (enter/leave) and engine overrides (e.g. form validation).
    auto show_tooltip = [this](ByteString const& text) {
        BMessage message(kMsgTooltipShow);
        message.AddString("text", text.characters());
        auto messenger = m_surface->messenger();
        if (messenger.IsValid())
            messenger.SendMessage(&message);
    };
    auto hide_tooltip = [this] {
        auto messenger = m_surface->messenger();
        if (messenger.IsValid())
            messenger.SendMessage(kMsgTooltipHide);
    };
    // Upstream 2026.51.1 removed on_request_tooltip_override / on_stop_tooltip_override: every tooltip (including
    // engine overrides such as form-validation messages) now arrives through on_enter_tooltip_area /
    // on_leave_tooltip_area, which the engine drives via apply_tooltip(). One enter/leave pair covers both paths.
    on_enter_tooltip_area = [show_tooltip](ByteString const& text) { show_tooltip(text); };
    on_leave_tooltip_area = [hide_tooltip] { hide_tooltip(); };
}

WebViewBridge::~WebViewBridge()
{
    VERIFY(Application::is_core_thread());
}

// ---- Frames ---------------------------------------------------------------------------------------------------

// server_did_paint() calls this right after swapping the front buffer and before on_ready_to_paint
// (ViewImplementation.cpp:209-217). Damage is relative to the previous frame, which our BBitmap still holds.
void WebViewBridge::did_accept_presented_backing_store(i32, Gfx::IntRect damage_rect)
{
    VERIFY(Application::is_core_thread());
    m_pending_damage = m_pending_damage.is_empty() ? damage_rect : m_pending_damage.united(damage_rect);
}

// Copies the new front buffer into the surface's BBitmap. This must happen here, synchronously: the only place the
// front buffer is released back to the compositor is the next server_did_paint() on this same thread
// (ViewImplementation.cpp:205-207), so nothing writes to it during the copy. The window thread only ever reads the
// copy. Zero-copy is not possible: cross-team clone_area needs B_CLONEABLE_AREA (src/system/kernel/vm/vm.cpp:2540)
// and the backing store is shm_open+mmap memory (LibCore/System.cpp:238-251).
void WebViewBridge::present_front_bitmap()
{
    VERIFY(Application::is_core_thread());
    // Upstream 2026.51.1 moved the front-buffer state out of ViewImplementation (m_front_bitmap / m_has_usable_bitmap
    // / last_painted_size are gone) into PageBackingStores. The frame on display is backing_stores().displayed_frame(),
    // carrying the same shared_image_buffer, its size and dpr. This is exactly what UI/Qt reads in current_paintable().
    auto frame = backing_stores().displayed_frame();
    if (!frame.has_value() || !frame->shared_image_buffer)
        return;
    auto bitmap = frame->shared_image_buffer->bitmap_if_present();
    if (!bitmap)
        return; // no CPU pixels: only the IOSurface/dmabuf variants lack them, and neither exists on Haiku
    // Gfx BGRA8888 stores (a<<24)|(r<<16)|(g<<8)|b (LibGfx/Color.h:139), memory bytes B,G,R,A on little-endian,
    // which is exactly B_RGB32 "BGR-" (headers/os/interface/GraphicsDefs.h:176). The premultiplied alpha byte is
    // ignored, as Qt ignores it with QImage::Format_RGB32 (UI/Qt/WebContentView.cpp:900).
    VERIFY(bitmap->format() == Gfx::BitmapFormat::BGRA8888 || bitmap->format() == Gfx::BitmapFormat::BGRx8888);

    auto size = frame->size;
    size.set_width(min(size.width(), bitmap->width()));
    size.set_height(min(size.height(), bitmap->height()));
    if (size.is_empty())
        return;

    {
        BAutolock locker(m_surface->lock);
        if (!m_surface->bitmap || m_surface->size != size) {
            delete m_surface->bitmap;
            m_surface->bitmap = new BBitmap(BRect(0, 0, size.width() - 1, size.height() - 1), 0, B_RGB32);
            if (m_surface->bitmap->InitCheck() != B_OK) {
                delete m_surface->bitmap;
                m_surface->bitmap = nullptr;
                m_surface->size = {};
                return;
            }
            m_surface->size = size;
            m_present_needs_full_copy = true;
        }

        auto copy_rect = m_present_needs_full_copy ? Gfx::IntRect { {}, size } : m_pending_damage.intersected({ {}, size });
        auto* destination = static_cast<u8*>(m_surface->bitmap->Bits());
        auto destination_pitch = static_cast<size_t>(m_surface->bitmap->BytesPerRow());
        auto row_bytes = static_cast<size_t>(copy_rect.width()) * 4;
        for (int y = copy_rect.top(); y < copy_rect.bottom(); ++y)
            __builtin_memcpy(destination + y * destination_pitch + copy_rect.left() * 4, bitmap->scanline_u8(y) + copy_rect.left() * 4, row_bytes);
        m_surface->damage = m_surface->damage.is_empty() ? copy_rect : m_surface->damage.united(copy_rect);
    }
    m_pending_damage = {};
    m_present_needs_full_copy = false;
    post_frame_ready();
}

// Never sends while holding the surface lock (it is a leaf lock, see PresentSurface.h).
void WebViewBridge::post_frame_ready()
{
    VERIFY(Application::is_core_thread());
    if (m_surface->frame_message_pending.exchange(true))
        return;
    auto messenger = m_surface->messenger();
    if (!messenger.IsValid() || messenger.SendMessage(kMsgFrameReady) != B_OK)
        m_surface->frame_message_pending = false; // not attached yet: AttachedToWindow() repaints everything
}

// ---- Geometry -------------------------------------------------------------------------------------------------

void WebViewBridge::set_viewport_from_window(Gfx::IntSize size)
{
    VERIFY(Application::is_core_thread());
    VERIFY(Application::is_core_thread());
    if (size.is_empty() || size == m_viewport_size)
        return;
    m_viewport_size = size;
    if (m_viewport_push_pending)
        return;
    m_viewport_push_pending = true;
    // One live resize produces a burst of FrameResized; push one viewport per loop turn.
    Core::deferred_invoke([view_id = view_id()] {
        auto view = WebView::ViewImplementation::find_view_by_id(view_id);
        if (!view.has_value())
            return;
        auto& self = static_cast<WebViewBridge&>(*view);
        self.m_viewport_push_pending = false;
        self.page().async_set_window_size(self.viewport_size());
        self.handle_resize(); // async_set_viewport(viewport_size(), m_device_pixel_ratio, ...) (ViewImplementation.cpp:2179-2190)
    });
}

Web::DevicePixelSize WebViewBridge::viewport_size() const
{
    VERIFY(Application::is_core_thread());
    return m_viewport_size.to_type<Web::DevicePixels>();
}

// The device pixel ratio is 1, so content and widget coordinates coincide (as in Qt at ratio 1, cpp:1591-1599).
Gfx::IntPoint WebViewBridge::to_content_position(Gfx::IntPoint widget_position) const
{
    VERIFY(Application::is_core_thread());
    return widget_position;
}

Gfx::IntPoint WebViewBridge::to_widget_position(Gfx::IntPoint content_position) const
{
    VERIFY(Application::is_core_thread());
    return content_position;
}

void WebViewBridge::update_zoom()
{
    VERIFY(Application::is_core_thread());
    ViewImplementation::update_zoom();
    handle_resize(); // Qt re-pushes the viewport after a zoom change (UI/Qt/WebContentView.cpp:1356-1360)
}

// Renamed from prepare_page_for_tab in 2026.51.1: the base now runs this for every page that comes to host one of the
// tab's navigables, and prepare_page_for_tab() is the non-virtual wrapper that adds the viewport/focus on top. The base
// sends preferences, force-dark and (via screen_rects() below) the screen geometry; the Haiku system theme and the
// initial window size are pushed here, as the old override did.
void WebViewBridge::prepare_page_for_navigable(WebView::WebContentPage& page)
{
    VERIFY(Application::is_core_thread());
    ViewImplementation::prepare_page_for_navigable(page);

    page.async_update_system_theme(make_system_theme());
    page.async_set_window_size(viewport_size());
}

// 2026.51.1 pulls screen geometry from this hook instead of the chrome pushing async_update_screen_rects() itself;
// base prepare_page_for_navigable() and update_screen_rects() send whatever this returns. Haiku reserves no area the
// page must avoid at this layer, so the available rect is the full screen, matching the old single-rect push.
Optional<WebView::ViewImplementation::ScreenRects> WebViewBridge::screen_rects() const
{
    VERIFY(Application::is_core_thread());
    BRect screen = BScreen(B_MAIN_SCREEN_ID).Frame();
    Web::DevicePixelRect rect { 0, 0, screen.IntegerWidth() + 1, screen.IntegerHeight() + 1 };
    Vector<Web::DevicePixelRect> rects;
    rects.append(rect);
    Vector<Web::DevicePixelRect> available_rects;
    available_rects.append(rect);
    return ScreenRects { move(rects), move(available_rects), 0 };
}

// ---- Cursor ---------------------------------------------------------------------------------------------------

static BCursorID cursor_id_for(Gfx::StandardCursor cursor)
{
    switch (cursor) {
    case Gfx::StandardCursor::Hidden:
        return B_CURSOR_ID_NO_CURSOR;
    case Gfx::StandardCursor::Crosshair:
        return B_CURSOR_ID_CROSS_HAIR;
    case Gfx::StandardCursor::IBeam:
        return B_CURSOR_ID_I_BEAM;
    case Gfx::StandardCursor::ResizeHorizontal:
    case Gfx::StandardCursor::ResizeColumn:
        return B_CURSOR_ID_RESIZE_EAST_WEST;
    case Gfx::StandardCursor::ResizeVertical:
    case Gfx::StandardCursor::ResizeRow:
        return B_CURSOR_ID_RESIZE_NORTH_SOUTH;
    case Gfx::StandardCursor::ResizeDiagonalTLBR:
        return B_CURSOR_ID_RESIZE_NORTH_WEST_SOUTH_EAST;
    case Gfx::StandardCursor::ResizeDiagonalBLTR:
        return B_CURSOR_ID_RESIZE_NORTH_EAST_SOUTH_WEST;
    case Gfx::StandardCursor::Hand:
        return B_CURSOR_ID_FOLLOW_LINK;
    case Gfx::StandardCursor::Help:
        return B_CURSOR_ID_HELP;
    case Gfx::StandardCursor::OpenHand:
        return B_CURSOR_ID_GRAB;
    case Gfx::StandardCursor::Drag:
        return B_CURSOR_ID_GRABBING;
    case Gfx::StandardCursor::DragCopy:
        return B_CURSOR_ID_COPY;
    case Gfx::StandardCursor::Move:
        return B_CURSOR_ID_MOVE;
    case Gfx::StandardCursor::Wait:
        return B_CURSOR_ID_PROGRESS;
    case Gfx::StandardCursor::Disallowed:
        return B_CURSOR_ID_NOT_ALLOWED;
    case Gfx::StandardCursor::Zoom:
        return B_CURSOR_ID_ZOOM_IN;
    case Gfx::StandardCursor::Eyedropper: // no Haiku eyedropper cursor; Qt falls back to the arrow too (cpp:1541-1545)
    case Gfx::StandardCursor::None:
    case Gfx::StandardCursor::Arrow:
        break;
    }
    return B_CURSOR_ID_SYSTEM_DEFAULT;
}

// Built here because an ImageCursor's pixels are Core-side state; the BCursor is then handed to the window.
void WebViewBridge::update_cursor(Gfx::Cursor const& cursor)
{
    VERIFY(Application::is_core_thread());
    BCursor* new_cursor = cursor.visit(
        [](Gfx::StandardCursor standard) { return new BCursor(cursor_id_for(standard)); },
        [](Gfx::ImageCursor const& image) -> BCursor* {
            auto const* source = image.bitmap.bitmap();
            if (!source)
                return new BCursor(B_CURSOR_ID_SYSTEM_DEFAULT);
            // B_RGBA32 cursors take straight alpha; Qt also reads these pixels as straight ARGB32 (cpp:1553).
            auto straight = MUST(source->clone());
            if (straight->alpha_type() == Gfx::AlphaType::Premultiplied)
                straight->set_alpha_type_destructive(Gfx::AlphaType::Unpremultiplied);
            BBitmap bitmap(BRect(0, 0, straight->width() - 1, straight->height() - 1), 0, B_RGBA32);
            for (int y = 0; y < straight->height(); ++y)
                __builtin_memcpy(static_cast<u8*>(bitmap.Bits()) + y * bitmap.BytesPerRow(), straight->scanline_u8(y), straight->width() * 4);
            return new BCursor(&bitmap, BPoint(image.hotspot.x(), image.hotspot.y()));
        });

    BMessenger messenger;
    {
        BAutolock locker(m_surface->lock);
        delete m_surface->pending_cursor;
        m_surface->pending_cursor = new_cursor;
        messenger = m_surface->page_view;
    }
    if (messenger.IsValid())
        messenger.SendMessage(kMsgCursorChanged);
}

// ---- Keys -----------------------------------------------------------------------------------------------------

// WebContent did not consume the key (ViewImplementation.cpp:900-928): hand the original message back to the view,
// which resumes Haiku's default handling. That is how Tab moves focus from the page to the location field.
// The original fields stay at the top level and only `what` changes: BWindow::_KeyboardNavigation() reads "bytes"
// and "modifiers" from CurrentMessage() (src/kits/interface/Window.cpp:3877-3889), so a wrapper message with the key
// nested inside it would never navigate.
void WebViewBridge::finish_handling_key_event(Web::KeyEvent const& event)
{
    VERIFY(Application::is_core_thread());
    if (event.type != Web::KeyEvent::Type::KeyDown || !event.browser_data)
        return;
    BMessage forward(as<KeyData>(*event.browser_data).message);
    if (forward.what != B_KEY_DOWN)
        return;
    forward.what = kMsgUnhandledKey;
    auto messenger = m_surface->messenger();
    if (messenger.IsValid())
        messenger.SendMessage(&forward);
}

}

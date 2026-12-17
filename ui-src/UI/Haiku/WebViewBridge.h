/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

#include <AK/NonnullOwnPtr.h>
#include <AK/NonnullRefPtr.h>
#include <LibGfx/Size.h>
#include <LibWebView/ViewImplementation.h>
#include <UI/Haiku/PresentSurface.h>

#include <Message.h>

namespace Ladybird {

// Original Haiku key message, carried through WebContent and back so an unconsumed key can resume Haiku's
// default handling (Tab navigation in BView::KeyDown). Mirrors Qt's KeyData (UI/Qt/WebContentView.cpp:1824-1831).
struct KeyData final : public Web::BrowserInputData {
    AK_ALLOC_WITH_KMALLOC;

    explicit KeyData(BMessage const& message)
        : message(message)
    {
    }

    BMessage message;
};

// The WebView::ViewImplementation of one tab. [C] only: constructed, used and destroyed on the Core thread
// (its constructor registers in a static map and creates a Core::Timer, ViewImplementation.cpp:72-87; its
// destructor closes the page, :104-105). It never touches a BView; frames reach the window through the shared
// PresentSurface, everything else through BMessenger.
// Every method VERIFYs that it runs on the Core thread. The engine's own owner-thread VERIFYs
// (LibIPC/Connection.cpp) guard only message receipt and dispatch, not async sends, so an input event pushed into
// ViewImplementation from a window thread is NOT caught by the engine: it races silently (measured by mutation).
class WebViewBridge final : public WebView::ViewImplementation {
public:
    AK_ALLOC_WITH_KMALLOC;

    static NonnullOwnPtr<WebViewBridge> create(Gfx::IntSize initial_viewport, WebView::IsPrivate = WebView::IsPrivate::No, Optional<WebView::CanonicalTraversable&> = {});
    virtual ~WebViewBridge() override;

    PresentSurface& surface() { return *m_surface; }
    NonnullRefPtr<PresentSurface> surface_ref() { return m_surface; }

    // Called (via post_to_core) from PageView::FrameResized. Coalesced to one viewport push per loop turn,
    // as Qt does (UI/Qt/WebContentView.cpp:1261-1272).
    void set_viewport_from_window(Gfx::IntSize);

    // [C] The viewport the page was last sized to (viewport_size() is the private ViewImplementation override).
    Gfx::IntSize viewport() const { return m_viewport_size; }

private:
    explicit WebViewBridge(Gfx::IntSize initial_viewport, WebView::IsPrivate);

    // ^WebView::ViewImplementation
    // Upstream 2026.51.1 renamed the per-tab page-setup hook: prepare_page_for_tab() is now a non-virtual wrapper
    // that calls the virtual prepare_page_for_navigable() for every page coming to host the tab's navigables.
    virtual void prepare_page_for_navigable(WebView::WebContentPage&) override;
    // The engine now pulls screen geometry from this hook (base prepare_page_for_navigable sends it) instead of the
    // chrome pushing async_update_screen_rects() directly; the push signature also changed (rects, available, index).
    virtual Optional<ScreenRects> screen_rects() const override;
    virtual void update_zoom() override;
    virtual Web::DevicePixelSize viewport_size() const override;
    virtual Gfx::IntPoint to_content_position(Gfx::IntPoint widget_position) const override;
    virtual Gfx::IntPoint to_widget_position(Gfx::IntPoint content_position) const override;
    virtual void did_accept_presented_backing_store(i32, Gfx::IntRect damage_rect) override;

    void present_front_bitmap();
    void post_frame_ready();
    void update_cursor(Gfx::Cursor const&);
    void finish_handling_key_event(Web::KeyEvent const&);

    NonnullRefPtr<PresentSurface> m_surface;
    Gfx::IntSize m_viewport_size;
    bool m_viewport_push_pending { false };
    Gfx::IntRect m_pending_damage;
    bool m_present_needs_full_copy { true };
};

}

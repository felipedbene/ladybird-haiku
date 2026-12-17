/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

#include <AK/Function.h>
#include <AK/NonnullRefPtr.h>
#include <AK/Vector.h>
#include <LibWebCommon/Page/InputEvent.h>
#include <UI/Haiku/PresentSurface.h>

#include <String.h>
#include <View.h>

namespace Ladybird {

class WebViewBridge;

// The page surface of one tab. [W] only: it lives on its BWindow's looper thread and is owned and deleted by the
// window like any BView. It holds no LibWebView pointer, only the bridge's view id (re-resolved on the Core thread
// with ViewImplementation::find_view_by_id, so input for a tab that has just closed is a no-op) and a reference to
// the shared PresentSurface.
class PageView final : public BView {
public:
    PageView(u64 tab_id, u64 view_id, NonnullRefPtr<PresentSurface>);
    virtual ~PageView() override;

    u64 tab_id() const { return m_tab_id; }

    // ^BView
    virtual void AttachedToWindow() override;
    virtual void DetachedFromWindow() override;
    virtual void Show() override;
    virtual void Draw(BRect update_rect) override;
    virtual void FrameResized(float width, float height) override;
    virtual void MouseDown(BPoint where) override;
    virtual void MouseUp(BPoint where) override;
    virtual void MouseMoved(BPoint where, uint32 transit, BMessage const* drag_message) override;
    virtual void KeyDown(char const* bytes, int32 num_bytes) override;
    virtual void KeyUp(char const* bytes, int32 num_bytes) override;
    virtual void MakeFocus(bool focus = true) override;
    virtual void WindowActivated(bool active) override;
    virtual void MessageReceived(BMessage*) override;

private:
    void post_to_bridge(Function<void(WebViewBridge&)>);
    void push_viewport();
    void push_focus();
    void enqueue_mouse_event(Web::MouseEvent::Type, BPoint where, Web::UIEvents::MouseButton, uint32 haiku_buttons, uint32 haiku_modifiers, int32 clicks, double wheel_delta_x = 0, double wheel_delta_y = 0);
    void enqueue_key_event(Web::KeyEvent::Type, char const* bytes, int32 num_bytes);
    void enqueue_modifier_key_events(uint32 old_modifiers, uint32 new_modifiers);
    void enqueue_unmapped_key_event(Web::KeyEvent::Type, BMessage const&);
    void set_hover_url(char const* url);        // link hover; nullptr/empty clears the bubble
    void draw_hover_bubble(BRect update_rect);  // bottom-left URL preview, painted over the page bitmap
    BRect hover_bubble_frame() const;

    u64 m_tab_id { 0 };
    u64 m_view_id { 0 };
    NonnullRefPtr<PresentSurface> m_surface;

    uint32 m_last_buttons { 0 };
    uint32 m_last_modifiers { 0 };
    BPoint m_last_mouse_position;
    Vector<int32> m_pressed_keys;
    BCursor* m_cursor { nullptr };

    BString m_hover_url;       // URL shown in the bottom-left bubble, empty when no link is hovered
    BRect m_hover_bubble_rect; // last bubble frame, for a tight invalidate when the hover changes
};

}

/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

#include <AK/ByteString.h>

#include <View.h>

class BMessage;

namespace Ladybird {

// The scheme of the page the security indicator reflects. Mapped from the tab's URL by the window.
enum class SecurityScheme : uint8 {
    Https, // encrypted transport: closed padlock
    Http,  // cleartext: open padlock, "not secure"
    File,  // local file: document glyph
    About, // chrome page (about:): info glyph
    Other, // data:, blob:, unknown: info glyph
};

SecurityScheme security_scheme_for_url(ByteString const& url);

// A small clickable indicator drawn at the left of the location field (issue #7). It is font-free -- the toolbar
// already avoids glyphs Noto Sans lacks -- so the padlock/document/info marks are vector-drawn here. A click posts
// the window the message it was given (kMsgCmdSiteInfo), which opens the site-info panel.
class SecurityButton final : public BView {
public:
    AK_ALLOC_WITH_KMALLOC;

    explicit SecurityButton(BMessage* message); // takes ownership of message
    virtual ~SecurityButton() override;

    void set_scheme(SecurityScheme);
    SecurityScheme scheme() const { return m_scheme; }

    virtual void AttachedToWindow() override;
    virtual void Draw(BRect update_rect) override;
    virtual void MouseDown(BPoint where) override;
    virtual void GetPreferredSize(float* width, float* height) override;

private:
    void draw_padlock(BPoint center, bool closed, rgb_color color);
    void draw_document(BPoint center, rgb_color color);
    void draw_info(BPoint center, rgb_color color);

    SecurityScheme m_scheme { SecurityScheme::Other };
    BMessage* m_message { nullptr };
};

}

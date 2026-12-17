/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <UI/Haiku/SecurityButton.h>

#include <AK/StringView.h>

#include <ControlLook.h>
#include <Message.h>
#include <Window.h>

namespace Ladybird {

SecurityScheme security_scheme_for_url(ByteString const& url)
{
    if (url.starts_with("https:"sv))
        return SecurityScheme::Https;
    if (url.starts_with("http:"sv))
        return SecurityScheme::Http;
    if (url.starts_with("file:"sv))
        return SecurityScheme::File;
    if (url.starts_with("about:"sv))
        return SecurityScheme::About;
    return SecurityScheme::Other;
}

static char const* tooltip_for(SecurityScheme scheme)
{
    switch (scheme) {
    case SecurityScheme::Https:
        return "Connection is secure (HTTPS)";
    case SecurityScheme::Http:
        return "Connection is not secure (HTTP)";
    case SecurityScheme::File:
        return "Local file";
    case SecurityScheme::About:
        return "Ladybird internal page";
    case SecurityScheme::Other:
        return "Site information";
    }
    return "Site information";
}

SecurityButton::SecurityButton(BMessage* message)
    : BView("security", B_WILL_DRAW)
    , m_message(message)
{
    SetToolTip(tooltip_for(m_scheme));
}

SecurityButton::~SecurityButton()
{
    delete m_message;
}

void SecurityButton::AttachedToWindow()
{
    SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
}

void SecurityButton::set_scheme(SecurityScheme scheme)
{
    if (m_scheme == scheme)
        return;
    m_scheme = scheme;
    SetToolTip(tooltip_for(m_scheme));
    Invalidate();
}

void SecurityButton::GetPreferredSize(float* width, float* height)
{
    if (width != nullptr)
        *width = 22;
    if (height != nullptr)
        *height = 22;
}

// The marks are drawn with filled/stroked rectangles and straight lines only -- the squared padlock reads
// clearly at 18 px and uses the most portable app_server primitives.
void SecurityButton::draw_padlock(BPoint center, bool closed, rgb_color color)
{
    SetHighColor(color);

    // Body: a filled rectangle.
    BRect body(center.x - 5, center.y - 1, center.x + 5, center.y + 8);
    FillRect(body);

    // Shackle: a squared arch of three lines above the body. Open shifts and shortens the right leg.
    SetPenSize(2.0f);
    float left = center.x - 3;
    float right = closed ? center.x + 3 : center.x + 5;
    float top = center.y - 6;
    StrokeLine(BPoint(left, center.y - 1), BPoint(left, top)); // left leg
    StrokeLine(BPoint(left, top), BPoint(right, top));         // top
    StrokeLine(BPoint(right, top), BPoint(right, closed ? center.y - 1 : center.y - 3)); // right leg
    SetPenSize(1.0f);

    // Keyhole punched in the view color.
    SetHighColor(ViewColor());
    FillRect(BRect(center.x - 1, center.y + 2, center.x + 1, center.y + 6));
}

void SecurityButton::draw_document(BPoint center, rgb_color color)
{
    SetHighColor(color);
    BRect page(center.x - 4, center.y - 6, center.x + 4, center.y + 6);
    StrokeRect(page);
    for (int i = 0; i < 3; ++i) {
        float y = center.y - 3 + i * 3;
        StrokeLine(BPoint(center.x - 2, y), BPoint(center.x + 2, y));
    }
}

void SecurityButton::draw_info(BPoint center, rgb_color color)
{
    SetHighColor(color);
    // A lowercase "i": dot plus stem, from two filled rectangles.
    FillRect(BRect(center.x - 1, center.y - 5, center.x + 1, center.y - 3)); // dot
    FillRect(BRect(center.x - 1, center.y - 1, center.x + 1, center.y + 6)); // stem
}

void SecurityButton::Draw(BRect)
{
    SetDrawingMode(B_OP_OVER);
    BPoint center = Bounds().LeftTop() + BPoint(Bounds().Width() / 2, Bounds().Height() / 2);

    rgb_color secure = make_color(0, 150, 60);
    rgb_color insecure = make_color(200, 110, 0);
    rgb_color neutral = ui_color(B_PANEL_TEXT_COLOR);

    switch (m_scheme) {
    case SecurityScheme::Https:
        draw_padlock(center, true, secure);
        break;
    case SecurityScheme::Http:
        draw_padlock(center, false, insecure);
        break;
    case SecurityScheme::File:
        draw_document(center, neutral);
        break;
    case SecurityScheme::About:
    case SecurityScheme::Other:
        draw_info(center, neutral);
        break;
    }
}

void SecurityButton::MouseDown(BPoint)
{
    if (m_message != nullptr && Window() != nullptr)
        Window()->PostMessage(m_message, Window());
}

}

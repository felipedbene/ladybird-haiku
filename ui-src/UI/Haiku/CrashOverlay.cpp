/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <UI/Haiku/CrashOverlay.h>

#include <Button.h>
#include <Font.h>
#include <LayoutBuilder.h>
#include <StringView.h>

namespace Ladybird {

CrashOverlay::CrashOverlay(BMessage* reload_message)
    : BView("crash overlay", B_WILL_DRAW | B_FRAME_EVENTS)
{
    // Opaque panel colour: the crashed tab's last web frame stays in the backing store underneath, so the overlay
    // has to cover it rather than compositing over it.
    SetViewUIColor(B_PANEL_BACKGROUND_COLOR);

    auto* heading = new BStringView("heading", "This page has crashed.");
    BFont heading_font(be_bold_font);
    heading_font.SetSize(heading_font.Size() * 1.4f);
    heading->SetFont(&heading_font);
    heading->SetAlignment(B_ALIGN_CENTER);

    m_url_label = new BStringView("url", "");
    m_url_label->SetAlignment(B_ALIGN_CENTER);
    m_url_label->SetHighUIColor(B_PANEL_TEXT_COLOR, B_DISABLED_LABEL_TINT);

    auto* message = new BStringView("message", "You can reload it to try again.");
    message->SetAlignment(B_ALIGN_CENTER);

    m_reload_button = new BButton("reload", "Reload", reload_message);

    // Centred both ways: glue on every side of a fixed centre column.
    BLayoutBuilder::Group<>(this, B_VERTICAL)
        .SetInsets(B_USE_WINDOW_SPACING)
        .AddGlue()
        .AddGroup(B_HORIZONTAL)
            .AddGlue()
            .AddGroup(B_VERTICAL, B_USE_SMALL_SPACING)
                .Add(heading)
                .Add(m_url_label)
                .Add(message)
                .AddStrut(B_USE_DEFAULT_SPACING)
                .AddGroup(B_HORIZONTAL)
                    .AddGlue()
                    .Add(m_reload_button)
                    .AddGlue()
                .End()
            .End()
            .AddGlue()
        .End()
        .AddGlue();
}

void CrashOverlay::set_failed_url(char const* url)
{
    m_url_label->SetText(url != nullptr ? url : "");
}

}

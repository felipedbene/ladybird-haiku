/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <UI/Haiku/Messages.h>
#include <UI/Haiku/ProfilePrompt.h>

#include <Button.h>
#include <LayoutBuilder.h>
#include <String.h>
#include <StringView.h>
#include <TextControl.h>

namespace Ladybird {

// Window-local control codes in this track's namespace byte 'q'.
enum : uint32 {
    kMsgProfileOk = four_cc('l', 'b', 'q', 'o'),
    kMsgProfileCancel = four_cc('l', 'b', 'q', 'c'),
};

ProfilePrompt::ProfilePrompt(BMessenger target)
    : BWindow(BRect(0, 0, 360, 10), "Open Profile", B_TITLED_WINDOW_LOOK, B_MODAL_APP_WINDOW_FEEL,
        B_AUTO_UPDATE_SIZE_LIMITS | B_NOT_ZOOMABLE | B_NOT_RESIZABLE | B_ASYNCHRONOUS_CONTROLS)
    , m_target(target)
{
    m_field = new BTextControl("profile", "Profile name:", "", nullptr);
    // Enter in the field submits, as a native dialog's default action would.
    m_field->SetMessage(new BMessage(kMsgProfileOk));

    auto* open_button = new BButton("open", "Open", new BMessage(kMsgProfileOk));
    auto* cancel_button = new BButton("cancel", "Cancel", new BMessage(kMsgProfileCancel));
    open_button->MakeDefault(true);

    BLayoutBuilder::Group<>(this, B_VERTICAL, B_USE_SMALL_SPACING)
        .SetInsets(B_USE_WINDOW_SPACING)
        .Add(new BStringView("explain", "Open a new window in a named profile (its own cookies, history and bookmarks)."))
        .Add(m_field)
        .AddGroup(B_HORIZONTAL, B_USE_SMALL_SPACING)
            .AddGlue()
            .Add(cancel_button)
            .Add(open_button)
        .End();

    m_field->MakeFocus(true);
}

void ProfilePrompt::MessageReceived(BMessage* message)
{
    switch (message->what) {
    case kMsgProfileOk:
        submit();
        return;
    case kMsgProfileCancel:
        Quit();
        return;
    default:
        BWindow::MessageReceived(message);
    }
}

void ProfilePrompt::submit()
{
    BString name = m_field != nullptr ? BString(m_field->Text()) : BString();
    name.Trim();
    if (name.Length() > 0) {
        BMessage request(kMsgNewProfileWindow);
        request.AddString("profile", name.String());
        m_target.SendMessage(&request);
    }
    Quit();
}

}

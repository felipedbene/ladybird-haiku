/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <UI/Haiku/ConsoleWindow.h>
#include <UI/Haiku/DevToolsMessages.h>

#include <AK/StringView.h>

#include <InterfaceDefs.h>
#include <LayoutBuilder.h>
#include <MessageFilter.h>
#include <ScrollView.h>
#include <String.h>
#include <TextControl.h>
#include <TextView.h>

#include <string.h>

namespace Ladybird {

namespace {

// BTextControl Invokes unreliably for a prompt (its Enter does nothing when the text is unchanged since focus,
// src/kits/interface/TextInput.cpp:99-103), so -- as the location field does in BrowserWindow -- a key filter on
// the prompt's text view turns Enter into an explicit submit message to the console looper.
class PromptKeyFilter final : public BMessageFilter {
public:
    explicit PromptKeyFilter(BLooper* window)
        : BMessageFilter(B_ANY_DELIVERY, B_ANY_SOURCE, B_KEY_DOWN)
        , m_window(window)
    {
    }

    virtual filter_result Filter(BMessage* message, BHandler**) override
    {
        char const* bytes = nullptr;
        if (message->FindString("bytes", &bytes) != B_OK || bytes == nullptr || bytes[0] == '\0' || bytes[1] != '\0')
            return B_DISPATCH_MESSAGE;
        if (bytes[0] == B_ENTER) {
            m_window->PostMessage(kMsgConsoleSubmit);
            return B_SKIP_MESSAGE;
        }
        return B_DISPATCH_MESSAGE;
    }

private:
    BLooper* m_window { nullptr };
};

// Colour each line by severity so the proof screenshot reads at a glance; default text otherwise.
rgb_color color_for(char const* level, int32 kind)
{
    if (kind == 1) // evaluated-expression result
        return make_color(40, 120, 40);
    if (kind == 2) // echoed prompt input
        return make_color(110, 110, 110);
    StringView l { level, level ? strlen(level) : 0 };
    if (l == "error"sv)
        return make_color(190, 30, 30);
    if (l == "warn"sv)
        return make_color(170, 110, 0);
    if (l == "info"sv)
        return make_color(30, 80, 170);
    return make_color(20, 20, 20);
}

}

ConsoleWindow::ConsoleWindow(BRect frame, BMessenger owner)
    : BWindow(frame, "Console", B_TITLED_WINDOW, B_AUTO_UPDATE_SIZE_LIMITS | B_ASYNCHRONOUS_CONTROLS)
    , m_owner(owner)
{
    m_log = new BTextView("log");
    m_log->MakeEditable(false);
    m_log->SetStylable(true);
    m_log->SetWordWrap(true);

    auto* scroll = new BScrollView("log scroll", m_log, 0, false, true);

    m_input = new BTextControl("prompt", ">", "", nullptr);
    m_input->SetMessage(nullptr);
    m_input->TextView()->AddFilter(new PromptKeyFilter(this));

    BLayoutBuilder::Group<>(this, B_VERTICAL, 0)
        .Add(scroll, 1.0f)
        .AddGroup(B_HORIZONTAL, B_USE_SMALL_SPACING)
            .SetInsets(B_USE_SMALL_SPACING, B_USE_SMALL_SPACING, B_USE_SMALL_SPACING, B_USE_SMALL_SPACING)
            .Add(m_input, 1.0f)
        .End();
}

ConsoleWindow::~ConsoleWindow() = default;

void ConsoleWindow::submit_input()
{
    BString text = m_input->Text();
    if (text.Length() == 0)
        return;
    append_line(nullptr, text.String(), 2); // echo the input locally

    BMessage input(kMsgConsoleInput);
    input.AddString("text", text.String());
    m_owner.SendMessage(&input);

    m_input->SetText("");
}

void ConsoleWindow::append_line(char const* level, char const* text, int32 kind)
{
    if (text == nullptr)
        text = "";

    BString line;
    if (kind == 2)
        line << "> " << text << "\n";
    else if (kind == 1)
        line << "< " << text << "\n";
    else if (level != nullptr && level[0] != '\0')
        line << "[" << level << "] " << text << "\n";
    else
        line << text << "\n";

    int32 start = m_log->TextLength();
    m_log->Insert(m_log->TextLength(), line.String(), line.Length());
    rgb_color color = color_for(level, kind);
    m_log->SetFontAndColor(start, m_log->TextLength(), nullptr, 0, &color);
    m_log->ScrollToOffset(m_log->TextLength());
}

void ConsoleWindow::MessageReceived(BMessage* message)
{
    switch (message->what) {
    case kMsgConsoleSubmit:
        submit_input();
        return;
    case kMsgConsoleAppend:
        append_line(message->GetString("level", ""), message->GetString("text", ""), message->GetInt32("kind", 0));
        return;
    case kMsgConsoleReset: {
        m_log->SetText("");
        BString title("Console");
        if (auto const* subtitle = message->GetString("title", ""); subtitle != nullptr && subtitle[0] != '\0')
            title << " \xE2\x80\x94 " << subtitle; // em dash
        SetTitle(title.String());
        return;
    }
    default:
        BWindow::MessageReceived(message);
    }
}

// The browser window owns this console for its whole life; closing it from the title bar only hides it so the
// owning window's pointer stays valid. The BrowserWindow tears it down for real with Quit() in its destructor.
bool ConsoleWindow::QuitRequested()
{
    if (!IsHidden())
        Hide();
    return false;
}

}

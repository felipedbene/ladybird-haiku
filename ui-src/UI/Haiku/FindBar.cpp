/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <UI/Haiku/FindBar.h>

#include <Button.h>
#include <CheckBox.h>
#include <LayoutBuilder.h>
#include <Looper.h>
#include <MessageFilter.h>
#include <String.h>
#include <StringView.h>
#include <TextControl.h>
#include <TextView.h>

namespace Ladybird {

namespace {

// Enter runs the next match, Shift+Enter the previous, Escape closes the bar. BTextControl has no usable Enter
// handling (see BrowserWindow's LocationKeyFilter), so a filter on the text view posts to the window instead.
class FindKeyFilter final : public BMessageFilter {
public:
    explicit FindKeyFilter(BLooper* window)
        : BMessageFilter(B_ANY_DELIVERY, B_ANY_SOURCE, B_KEY_DOWN)
        , m_window(window)
    {
    }

    virtual filter_result Filter(BMessage* message, BHandler**) override
    {
        char const* bytes = nullptr;
        if (message->FindString("bytes", &bytes) != B_OK || !bytes || bytes[0] == '\0' || bytes[1] != '\0')
            return B_DISPATCH_MESSAGE;
        if (bytes[0] == B_ESCAPE) {
            m_window->PostMessage(kMsgFindClose);
            return B_SKIP_MESSAGE;
        }
        if (bytes[0] == B_ENTER) {
            int32 modifiers = 0;
            message->FindInt32("modifiers", &modifiers);
            m_window->PostMessage((modifiers & B_SHIFT_KEY) ? kMsgCmdFindPrevious : kMsgCmdFindNext);
            return B_SKIP_MESSAGE;
        }
        return B_DISPATCH_MESSAGE;
    }

private:
    BLooper* m_window { nullptr };
};

}

FindBar::FindBar()
    : BView("find bar", B_WILL_DRAW | B_FRAME_EVENTS)
{
    m_text = new BTextControl("find text", nullptr, "", nullptr);
    m_text->SetModificationMessage(new BMessage(kMsgFindQueryChanged));

    m_result = new BStringView("find result", "");

    // Text labels rather than glyphs, like the toolbar: the default UI font carries no chevron glyphs.
    m_previous = new BButton("find previous", "Previous", new BMessage(kMsgCmdFindPrevious));
    m_next = new BButton("find next", "Next", new BMessage(kMsgCmdFindNext));
    m_match_case = new BCheckBox("match case", "Match case", new BMessage(kMsgFindQueryChanged));
    m_close = new BButton("find close", "Close", new BMessage(kMsgFindClose));

    // Keep key focus on the text field; the controls are reachable by mouse, never by Tab, so typing keeps
    // searching (same rule the toolbar buttons follow).
    for (auto* button : { m_previous, m_next, m_close })
        button->SetFlags(button->Flags() & ~B_NAVIGABLE);
    m_match_case->SetFlags(m_match_case->Flags() & ~B_NAVIGABLE);
    for (auto* button : { m_previous, m_next, m_close })
        button->SetExplicitMaxSize(BSize(button->PreferredSize().width, B_SIZE_UNSET));

    BLayoutBuilder::Group<>(this, B_HORIZONTAL, B_USE_SMALL_SPACING)
        .SetInsets(B_USE_SMALL_SPACING, B_USE_SMALL_SPACING, B_USE_SMALL_SPACING, B_USE_SMALL_SPACING)
        .Add(m_text, 10.0f)
        .Add(m_result)
        .Add(m_previous)
        .Add(m_next)
        .Add(m_match_case)
        .Add(m_close);
}

void FindBar::AttachedToWindow()
{
    BView::AttachedToWindow();
    // Every control and the Enter/Escape filter report to the window (BrowserWindow::MessageReceived).
    m_text->SetTarget(Window());
    m_previous->SetTarget(Window());
    m_next->SetTarget(Window());
    m_match_case->SetTarget(Window());
    m_close->SetTarget(Window());
    m_text->TextView()->AddFilter(new FindKeyFilter(Window()));
}

ByteString FindBar::query() const
{
    return ByteString { m_text->Text() };
}

bool FindBar::match_case() const
{
    return m_match_case->Value() == B_CONTROL_ON;
}

void FindBar::set_query(ByteString const& query)
{
    if (query != m_text->Text())
        m_text->SetText(query.characters());
}

void FindBar::set_match_case(bool on)
{
    m_match_case->SetValue(on ? B_CONTROL_ON : B_CONTROL_OFF);
}

void FindBar::focus_field()
{
    m_text->MakeFocus(true);
    m_text->TextView()->SelectAll();
}

void FindBar::update_result(bool has_count, i64 current_index, i64 total)
{
    if (!has_count) {
        // No query, or a search still in flight: no count, both directions available.
        m_result->SetText("");
        m_previous->SetEnabled(true);
        m_next->SetEnabled(true);
        return;
    }
    if (total <= 0) {
        m_result->SetText("No matches");
        m_previous->SetEnabled(false);
        m_next->SetEnabled(false);
        return;
    }
    BString text;
    text.SetToFormat("%lld of %lld", static_cast<long long>(current_index + 1), static_cast<long long>(total));
    m_result->SetText(text.String());
    m_previous->SetEnabled(true);
    m_next->SetEnabled(true);
}

}

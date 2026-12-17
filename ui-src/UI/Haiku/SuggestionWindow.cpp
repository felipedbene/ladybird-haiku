/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <UI/Haiku/Messages.h>
#include <UI/Haiku/SuggestionWindow.h>

#include <ControlLook.h>
#include <Font.h>
#include <LayoutBuilder.h>
#include <ListItem.h>
#include <ListView.h>
#include <Message.h>
#include <ScrollView.h>

namespace Ladybird {

static constexpr float kRowPadding = 4;
static constexpr int kMaxVisibleRows = 8;

// One suggestion row: a primary line (the URL or search text) and an optional dimmed secondary line
// (for example "Search with DuckDuckGo", or a page title).
class SuggestionItem final : public BListItem {
public:
    AK_ALLOC_WITH_KMALLOC;

    SuggestionItem(BString primary, BString secondary)
        : m_primary(move(primary))
        , m_secondary(move(secondary))
    {
    }

    virtual void Update(BView* owner, BFont const* font) override
    {
        BListItem::Update(owner, font);
        font_height fh;
        font->GetHeight(&fh);
        m_line_height = fh.ascent + fh.descent + fh.leading;
        float lines = m_secondary.IsEmpty() ? 1 : 2;
        SetHeight(m_line_height * lines + kRowPadding * 2);
    }

    virtual void DrawItem(BView* owner, BRect frame, bool) override
    {
        rgb_color text = ui_color(B_LIST_ITEM_TEXT_COLOR);
        if (IsSelected()) {
            owner->SetHighColor(ui_color(B_LIST_SELECTED_BACKGROUND_COLOR));
            owner->FillRect(frame);
            text = ui_color(B_LIST_SELECTED_ITEM_TEXT_COLOR);
        } else {
            owner->SetHighColor(ui_color(B_LIST_BACKGROUND_COLOR));
            owner->FillRect(frame);
        }

        font_height fh;
        owner->GetFontHeight(&fh);
        float baseline = frame.top + kRowPadding + fh.ascent;

        owner->SetHighColor(text);
        owner->SetDrawingMode(B_OP_OVER);
        owner->DrawString(m_primary.String(), BPoint(frame.left + kRowPadding + 2, baseline));

        if (!m_secondary.IsEmpty()) {
            rgb_color dim = text;
            dim.alpha = 150;
            owner->SetHighColor(dim);
            owner->DrawString(m_secondary.String(), BPoint(frame.left + kRowPadding + 2, baseline + m_line_height));
        }
    }

private:
    BString m_primary;
    BString m_secondary;
    float m_line_height { 0 };
};

// Choose a row on a single click, as a browser omnibox does (BListView invokes on double-click by default).
class SuggestionListView final : public BListView {
public:
    AK_ALLOC_WITH_KMALLOC;

    explicit SuggestionListView(char const* name)
        : BListView(name, B_SINGLE_SELECTION_LIST)
    {
    }

    virtual void MouseDown(BPoint where) override
    {
        int32 index = IndexOf(where);
        if (index < 0)
            return;
        Select(index);
        Invoke();
    }
};

SuggestionWindow::SuggestionWindow(BMessenger target)
    : BWindow(BRect(-2000, -2000, -1900, -1900), "suggestions",
          B_NO_BORDER_WINDOW_LOOK, B_FLOATING_APP_WINDOW_FEEL,
          B_AVOID_FOCUS | B_AVOID_FRONT | B_NOT_MOVABLE | B_NOT_RESIZABLE | B_NOT_CLOSABLE | B_NOT_ZOOMABLE | B_NOT_MINIMIZABLE | B_AUTO_UPDATE_SIZE_LIMITS)
    , m_target(target)
{
    m_list = new SuggestionListView("suggestions");
    m_list->SetInvocationMessage(new BMessage(kMsgOmniChosen));
    m_list->SetTarget(this);

    auto* scroll = new BScrollView("scroll", m_list, 0, false, true, B_PLAIN_BORDER);
    BLayoutBuilder::Group<>(this, B_VERTICAL, 0).Add(scroll);

    Run();  // start the looper; the off-screen frame above keeps it invisible
    Hide(); // Hide() locks the looper itself
}

void SuggestionWindow::update(Vector<BString> const& disps, Vector<BString> const& subs, BRect screen_frame)
{
    if (!LockLooper())
        return;

    while (BListItem* item = m_list->RemoveItem(static_cast<int32>(0)))
        delete item;

    for (size_t i = 0; i < disps.size(); ++i) {
        BString sub = i < subs.size() ? subs[i] : BString();
        m_list->AddItem(new SuggestionItem(disps[i], sub));
    }

    if (m_list->CountItems() == 0) {
        if (!IsHidden())
            Hide();
        UnlockLooper();
        return;
    }

    // Size to the rows (capped) and align the panel under the location field.
    float height = 0;
    int shown = 0;
    for (int32 i = 0; i < m_list->CountItems() && shown < kMaxVisibleRows; ++i, ++shown)
        height += m_list->ItemAt(i)->Height();
    height += 4; // border

    float width = screen_frame.Width();
    ResizeTo(width, height);
    MoveTo(screen_frame.left, screen_frame.bottom + 1);

    if (IsHidden())
        Show();

    UnlockLooper();
}

void SuggestionWindow::close_panel()
{
    if (!LockLooper())
        return;
    if (!IsHidden())
        Hide();
    m_list->DeselectAll();
    UnlockLooper();
}

void SuggestionWindow::move_selection(int direction)
{
    if (!LockLooper())
        return;
    int32 count = m_list->CountItems();
    if (count > 0) {
        int32 current = m_list->CurrentSelection(0);
        int32 next;
        if (current < 0)
            next = direction > 0 ? 0 : count - 1;
        else
            next = (current + direction + count) % count;
        m_list->Select(next);
        m_list->ScrollToSelection();
    }
    UnlockLooper();
}

int32 SuggestionWindow::selected_row()
{
    if (!LockLooper())
        return -1;
    int32 row = m_list->CurrentSelection(0);
    UnlockLooper();
    return row;
}

int32 SuggestionWindow::row_count()
{
    if (!LockLooper())
        return 0;
    int32 count = m_list->CountItems();
    UnlockLooper();
    return count;
}

bool SuggestionWindow::is_showing()
{
    if (!LockLooper())
        return false;
    bool showing = !IsHidden();
    UnlockLooper();
    return showing;
}

void SuggestionWindow::MessageReceived(BMessage* message)
{
    if (message->what == kMsgOmniChosen) {
        // The list was clicked/invoked: forward the chosen row to the owning window.
        BMessage chosen(kMsgOmniChosen);
        chosen.AddInt32("row", m_list->CurrentSelection(0));
        m_target.SendMessage(&chosen);
        return;
    }
    BWindow::MessageReceived(message);
}

}

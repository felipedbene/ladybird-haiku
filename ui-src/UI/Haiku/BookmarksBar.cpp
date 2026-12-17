/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <UI/Haiku/BookmarksBar.h>

#include <math.h>

#include <Button.h>
#include <Font.h>
#include <InterfaceDefs.h>
#include <MenuItem.h>
#include <Message.h>
#include <PopUpMenu.h>
#include <Window.h>

namespace Ladybird {

namespace {

// Bar-internal codes (namespace byte 'O'): a root button was pressed, routed to the bar so it can tell a
// bookmark from a folder. "idx" is the index into m_top.
constexpr uint32 kBarItemPressed = four_cc('l', 'b', 'O', 'I');

constexpr float kItemMaxWidth = 220.0f;
constexpr float kPad = 4.0f;

BString shorten(BString const& text)
{
    // Keep bar labels compact; the full URL is on the button tooltip-free click path anyway.
    if (text.Length() <= 40)
        return text;
    BString out(text);
    out.Truncate(39);
    out << B_UTF8_ELLIPSIS;
    return out;
}

}

BookmarksBar::BookmarksBar()
    : BView("bookmarks bar", B_WILL_DRAW | B_FRAME_EVENTS)
{
    SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
    float height = ceilf(be_plain_font->Size()) + 14.0f;
    SetExplicitMinSize(BSize(B_SIZE_UNSET, height));
    SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, height));
}

void BookmarksBar::set_entries(AK::Vector<BookmarkEntry> const& entries)
{
    m_top.clear();
    for (size_t i = 0; i < entries.size(); ++i) {
        auto const& entry = entries[i];
        if (entry.depth != 0)
            continue;

        TopItem item;
        item.is_folder = entry.is_folder;
        if (entry.is_folder) {
            item.label = entry.title.Length() > 0 ? entry.title : BString("(folder)");
            // Flatten the folder's descendant bookmarks (skip nested folder rows, keep their bookmarks).
            for (size_t j = i + 1; j < entries.size() && entries[j].depth > 0; ++j) {
                if (entries[j].is_folder)
                    continue;
                Child child;
                child.url = entries[j].url;
                child.title = entries[j].title.Length() > 0 ? entries[j].title : entries[j].url;
                item.children.append(child);
            }
        } else {
            item.url = entry.url;
            item.label = entry.title.Length() > 0 ? entry.title : entry.url;
        }
        m_top.append(item);
    }

    rebuild();
}

void BookmarksBar::rebuild()
{
    for (auto* button : m_buttons) {
        button->RemoveSelf();
        delete button;
    }
    m_buttons.clear();

    for (size_t i = 0; i < m_top.size(); ++i) {
        BString label = shorten(m_top[i].label);
        if (m_top[i].is_folder)
            label << " \xE2\x96\xBE"; // U+25BE, small down triangle
        auto* message = new BMessage(kBarItemPressed);
        message->AddInt32("idx", static_cast<int32>(i));
        auto* button = new BButton("bookmark", label.String(), message);
        button->SetFlags(button->Flags() & ~B_NAVIGABLE);
        AddChild(button);
        if (Window() != nullptr)
            button->SetTarget(BMessenger(this));
        m_buttons.append(button);
    }

    relayout();
}

void BookmarksBar::AttachedToWindow()
{
    BView::AttachedToWindow();
    m_window = BMessenger(Window());
    for (auto* button : m_buttons)
        button->SetTarget(BMessenger(this));
    if (m_overflow != nullptr)
        m_overflow->SetTarget(BMessenger(this));
    relayout();
}

void BookmarksBar::FrameResized(float width, float height)
{
    BView::FrameResized(width, height);
    relayout();
}

void BookmarksBar::Draw(BRect updateRect)
{
    BView::Draw(updateRect);
    // A hairline under the bar to separate it from the page.
    rgb_color shadow = tint_color(ui_color(B_PANEL_BACKGROUND_COLOR), B_DARKEN_2_TINT);
    SetHighColor(shadow);
    StrokeLine(BPoint(Bounds().left, Bounds().bottom), BPoint(Bounds().right, Bounds().bottom));
}

void BookmarksBar::relayout()
{
    float const width = Bounds().Width();
    float const item_height = max(14.0f, Bounds().Height() - 4.0f);

    AK::Vector<float> widths;
    float total = kPad;
    for (auto* button : m_buttons) {
        float w = min(button->PreferredSize().width, kItemMaxWidth);
        widths.append(w);
        total += w + kPad;
    }

    float const overflow_width = 36.0f;
    bool const need_overflow = total > width && !m_buttons.is_empty();
    float const limit = need_overflow ? (width - overflow_width - kPad) : width;

    float x = kPad;
    m_has_overflow = false;
    m_first_overflow = m_buttons.size();
    for (size_t i = 0; i < m_buttons.size(); ++i) {
        if (!m_has_overflow && x + widths[i] <= limit) {
            m_buttons[i]->MoveTo(x, 2.0f);
            m_buttons[i]->ResizeTo(widths[i], item_height);
            if (m_buttons[i]->IsHidden(m_buttons[i]))
                m_buttons[i]->Show();
            x += widths[i] + kPad;
        } else {
            if (!m_has_overflow) {
                m_has_overflow = true;
                m_first_overflow = i;
            }
            if (!m_buttons[i]->IsHidden(m_buttons[i]))
                m_buttons[i]->Hide();
        }
    }

    if (m_has_overflow) {
        if (m_overflow == nullptr) {
            m_overflow = new BButton("overflow", B_UTF8_ELLIPSIS, new BMessage(kMsgBookmarkBarOverflow));
            m_overflow->SetFlags(m_overflow->Flags() & ~B_NAVIGABLE);
            AddChild(m_overflow);
            if (Window() != nullptr)
                m_overflow->SetTarget(BMessenger(this));
        }
        m_overflow->MoveTo(x, 2.0f);
        m_overflow->ResizeTo(overflow_width, item_height);
        if (m_overflow->IsHidden(m_overflow))
            m_overflow->Show();
    } else if (m_overflow != nullptr && !m_overflow->IsHidden(m_overflow)) {
        m_overflow->Hide();
    }

    Invalidate();
}

void BookmarksBar::run_menu(AK::Vector<Child> const& items, BButton* anchor)
{
    if (items.is_empty() || anchor == nullptr)
        return;
    auto* menu = new BPopUpMenu("bookmarks", false, false);
    for (auto const& child : items) {
        auto* message = new BMessage(kMsgBookmarkBarClicked);
        message->AddString("url", child.url);
        auto* item = new BMenuItem(shorten(child.title).String(), message);
        menu->AddItem(item);
    }
    // Synchronous, like the window's <select> and context menus: it blocks this looper while open and returns the
    // chosen item. Forward its URL to the window afterwards rather than relying on an async delivery.
    BPoint where = anchor->ConvertToScreen(BPoint(0, anchor->Bounds().Height()));
    BMenuItem* chosen = menu->Go(where, false, true, false);
    if (chosen != nullptr && chosen->Message() != nullptr) {
        char const* url = nullptr;
        if (chosen->Message()->FindString("url", &url) == B_OK && url != nullptr) {
            BMessage click(kMsgBookmarkBarClicked);
            click.AddString("url", url);
            m_window.SendMessage(&click);
        }
    }
    delete menu;
}

void BookmarksBar::MessageReceived(BMessage* message)
{
    switch (message->what) {
    case kBarItemPressed: {
        int32 index = message->GetInt32("idx", -1);
        if (index < 0 || static_cast<size_t>(index) >= m_top.size())
            return;
        auto const& item = m_top[index];
        if (item.is_folder) {
            run_menu(item.children, index < static_cast<int32>(m_buttons.size()) ? m_buttons[index] : nullptr);
        } else {
            BMessage click(kMsgBookmarkBarClicked);
            click.AddString("url", item.url);
            m_window.SendMessage(&click);
        }
        return;
    }
    case kMsgBookmarkBarOverflow: {
        AK::Vector<Child> items;
        for (size_t i = m_first_overflow; i < m_top.size(); ++i) {
            if (m_top[i].is_folder) {
                for (auto const& child : m_top[i].children)
                    items.append(child);
            } else {
                items.append({ m_top[i].url, m_top[i].label });
            }
        }
        run_menu(items, m_overflow);
        return;
    }
    default:
        BView::MessageReceived(message);
    }
}

}

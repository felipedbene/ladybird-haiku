/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <UI/Haiku/BookmarksWindow.h>

#include <Button.h>
#include <InterfaceDefs.h>
#include <LayoutBuilder.h>
#include <ListItem.h>
#include <ListView.h>
#include <Message.h>
#include <ScrollView.h>
#include <String.h>
#include <TextControl.h>

namespace Ladybird {

namespace {

// Manage-window-internal codes (namespace byte 'O').
constexpr uint32 kManageOpen = four_cc('l', 'b', 'O', '1');
constexpr uint32 kManageRename = four_cc('l', 'b', 'O', '2');
constexpr uint32 kManageDelete = four_cc('l', 'b', 'O', '3');
constexpr uint32 kEditOk = four_cc('l', 'b', 'O', '6');
constexpr uint32 kEditCancel = four_cc('l', 'b', 'O', '7');

BString shorten(BString const& text, int32 limit)
{
    if (text.Length() <= limit)
        return text;
    BString out(text);
    out.Truncate(limit - 1);
    out << B_UTF8_ELLIPSIS;
    return out;
}

// A two-field (Name, URL) editor. Replies exactly once with `reply_what` and quits.
class BookmarkEditWindow final : public BWindow {
public:
    BookmarkEditWindow(BMessenger target, uint32 reply_what, BString id, BString title, BString url, char const* window_title)
        : BWindow(BRect(200, 200, 640, 320), window_title, B_TITLED_WINDOW_LOOK, B_FLOATING_ALL_WINDOW_FEEL,
              B_NOT_ZOOMABLE | B_NOT_MINIMIZABLE | B_AUTO_UPDATE_SIZE_LIMITS | B_ASYNCHRONOUS_CONTROLS | B_CLOSE_ON_ESCAPE)
        , m_target(target)
        , m_reply_what(reply_what)
        , m_id(id)
    {
        m_name = new BTextControl("name", "Name:", title.String(), nullptr);
        m_url = new BTextControl("url", "URL:", url.String(), nullptr);
        auto* ok = new BButton("ok", "OK", new BMessage(kEditOk));
        auto* cancel = new BButton("cancel", "Cancel", new BMessage(kEditCancel));
        BLayoutBuilder::Group<>(this, B_VERTICAL, B_USE_DEFAULT_SPACING)
            .SetInsets(B_USE_WINDOW_SPACING)
            .Add(m_name)
            .Add(m_url)
            .AddGroup(B_HORIZONTAL)
                .AddGlue()
                .Add(cancel)
                .Add(ok)
            .End();
        SetDefaultButton(ok);
        m_name->MakeFocus(true);
        CenterOnScreen();
    }

    virtual void MessageReceived(BMessage* message) override
    {
        switch (message->what) {
        case kEditOk:
            reply();
            Quit();
            return;
        case kEditCancel:
            Quit();
            return;
        default:
            BWindow::MessageReceived(message);
        }
    }

private:
    void reply()
    {
        BString url(m_url->Text());
        if (url.Length() == 0)
            return;
        BMessage message(m_reply_what);
        if (m_id.Length() > 0)
            message.AddString("id", m_id);
        message.AddString("title", m_name->Text());
        message.AddString("url", url);
        m_target.SendMessage(&message);
    }

    BMessenger m_target;
    uint32 m_reply_what { 0 };
    BString m_id;
    BTextControl* m_name { nullptr };
    BTextControl* m_url { nullptr };
};

}

void show_bookmark_edit_dialog(BMessenger target, uint32 reply_what, BString id, BString title, BString url, char const* window_title)
{
    auto* window = new BookmarkEditWindow(target, reply_what, id, title, url, window_title);
    window->Show();
}

BookmarksWindow::BookmarksWindow(BMessenger browser_window, AK::Vector<BookmarkEntry> entries)
    : BWindow(BRect(220, 180, 700, 560), "Manage Bookmarks", B_TITLED_WINDOW_LOOK, B_NORMAL_WINDOW_FEEL,
          B_AUTO_UPDATE_SIZE_LIMITS | B_ASYNCHRONOUS_CONTROLS | B_CLOSE_ON_ESCAPE)
    , m_browser(browser_window)
{
    m_list = new BListView("bookmark list", B_SINGLE_SELECTION_LIST);
    m_list->SetInvocationMessage(new BMessage(kManageOpen));
    auto* scroll = new BScrollView("scroll", m_list, 0, false, true);

    auto* open = new BButton("open", "Open", new BMessage(kManageOpen));
    auto* rename = new BButton("rename", "Rename", new BMessage(kManageRename));
    auto* remove = new BButton("delete", "Delete", new BMessage(kManageDelete));
    auto* close = new BButton("close", "Close", new BMessage(B_QUIT_REQUESTED));

    BLayoutBuilder::Group<>(this, B_VERTICAL, B_USE_SMALL_SPACING)
        .SetInsets(B_USE_WINDOW_SPACING)
        .Add(scroll, 1.0f)
        .AddGroup(B_HORIZONTAL, B_USE_SMALL_SPACING)
            .Add(open)
            .Add(rename)
            .Add(remove)
            .AddGlue()
            .Add(close)
        .End();

    populate(entries);
}

void BookmarksWindow::populate(AK::Vector<BookmarkEntry> const& entries)
{
    int32 previous = m_list->CurrentSelection(0);
    while (BListItem* item = m_list->RemoveItem(static_cast<int32>(0)))
        delete item;

    m_entries = entries;
    for (auto const& entry : m_entries) {
        BString label;
        for (int32 d = 0; d < entry.depth; ++d)
            label << "    ";
        if (entry.is_folder) {
            label << "[ " << (entry.title.Length() > 0 ? entry.title : BString("folder")) << " ]";
        } else {
            BString title = entry.title.Length() > 0 ? entry.title : entry.url;
            label << shorten(title, 48);
            if (entry.url.Length() > 0)
                label << "   " << shorten(entry.url, 60);
        }
        m_list->AddItem(new BStringItem(label.String()));
    }

    if (previous >= 0 && previous < static_cast<int32>(m_entries.size()))
        m_list->Select(previous);
}

BookmarkEntry const* BookmarksWindow::selected_entry() const
{
    int32 index = m_list->CurrentSelection(0);
    if (index < 0 || static_cast<size_t>(index) >= m_entries.size())
        return nullptr;
    return &m_entries[index];
}

void BookmarksWindow::MessageReceived(BMessage* message)
{
    switch (message->what) {
    case kManageOpen: {
        auto const* entry = selected_entry();
        if (entry == nullptr || entry->is_folder || entry->url.Length() == 0)
            return;
        BMessage open(kMsgBookmarkOpen);
        open.AddString("url", entry->url);
        m_browser.SendMessage(&open);
        return;
    }
    case kManageRename: {
        auto const* entry = selected_entry();
        if (entry == nullptr || entry->is_folder)
            return;
        show_bookmark_edit_dialog(m_browser, kMsgBookmarkEditConfirmed, entry->id, entry->title, entry->url, "Edit Bookmark");
        return;
    }
    case kManageDelete: {
        auto const* entry = selected_entry();
        if (entry == nullptr)
            return;
        BMessage remove(kMsgBookmarkRemove);
        remove.AddString("id", entry->id);
        m_browser.SendMessage(&remove);
        return;
    }
    case kMsgBookmarkManagerRefresh: {
        AK::Vector<BookmarkEntry> entries;
        parse_bookmark_entries(*message, entries);
        populate(entries);
        return;
    }
    default:
        BWindow::MessageReceived(message);
    }
}

bool BookmarksWindow::QuitRequested()
{
    if (!m_notified_closed) {
        m_notified_closed = true;
        BMessage closed(kMsgBookmarkManagerClosed);
        m_browser.SendMessage(&closed);
    }
    return true;
}

}

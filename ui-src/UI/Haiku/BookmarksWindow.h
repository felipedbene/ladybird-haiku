/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

#include <AK/Vector.h>
#include <UI/Haiku/Bookmarks.h>

#include <Messenger.h>
#include <Window.h>

class BListView;

namespace Ladybird {

// A small name/URL editor used both for "Add bookmark" (Cmd+D, empty id) and "Rename" from the manager (id set).
// [W]. Asynchronous: on OK it sends `reply_what` ("id" when non-empty, "title", "url") to `target` and quits.
void show_bookmark_edit_dialog(BMessenger target, uint32 reply_what, BString id, BString title, BString url, char const* window_title);

// The "Manage Bookmarks" window: a flat, depth-indented list of the tree with Open / Rename / Delete. [W]. It
// owns no store; it sends kMsgBookmarkOpen / kMsgBookmarkEditConfirmed / kMsgBookmarkRemove to the BrowserWindow
// and is refreshed by kMsgBookmarkManagerRefresh. It tells the BrowserWindow when it closes.
class BookmarksWindow final : public BWindow {
public:
    BookmarksWindow(BMessenger browser_window, AK::Vector<BookmarkEntry> entries);

    virtual void MessageReceived(BMessage*) override;
    virtual bool QuitRequested() override;

private:
    void populate(AK::Vector<BookmarkEntry> const&);
    BookmarkEntry const* selected_entry() const;

    BMessenger m_browser;
    BListView* m_list { nullptr };
    AK::Vector<BookmarkEntry> m_entries; // parallel to the list items
    bool m_notified_closed { false };
};

}

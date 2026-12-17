/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

#include <AK/Vector.h>
#include <UI/Haiku/Bookmarks.h>

#include <Messenger.h>
#include <String.h>
#include <View.h>

class BButton;

namespace Ladybird {

// The bookmarks bar: a strip under the toolbar, part of the window's chrome (hidden as a unit in fullscreen).
// [W] only. One button per root item; a bookmark navigates the current tab, a folder opens a pop-up of its
// (flattened) bookmarks, and items that do not fit go into an overflow pop-up. It owns no store: the window hands
// it the current tree with set_entries() and routes a click back to the Core thread as kMsgBookmarkBarClicked.
class BookmarksBar final : public BView {
public:
    BookmarksBar();

    void set_entries(AK::Vector<BookmarkEntry> const&);

    virtual void AttachedToWindow() override;
    virtual void FrameResized(float width, float height) override;
    virtual void Draw(BRect updateRect) override;
    virtual void MessageReceived(BMessage*) override;

private:
    struct Child {
        BString url;
        BString title;
    };
    struct TopItem {
        BString label;
        bool is_folder { false };
        BString url;              // bookmark only
        AK::Vector<Child> children; // folder only, flattened to bookmarks
    };

    void rebuild();
    void relayout();
    void run_menu(AK::Vector<Child> const& items, BButton* anchor);

    BMessenger m_window;             // the BrowserWindow; click target on the Core round-trip
    AK::Vector<TopItem> m_top;
    AK::Vector<BButton*> m_buttons;  // parallel to m_top
    BButton* m_overflow { nullptr };
    size_t m_first_overflow { 0 };   // index into m_top of the first item in the overflow menu
    bool m_has_overflow { false };
};

}

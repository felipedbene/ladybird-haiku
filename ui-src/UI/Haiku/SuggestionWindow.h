/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

#include <AK/Vector.h>

#include <ListView.h>
#include <String.h>
#include <Window.h>

class BListView;

namespace Ladybird {

// The omnibox suggestion dropdown (issue #7). A borderless floating window that never takes focus, so the
// location field keeps the caret and keystrokes keep flowing while it is up (the same model BMenu uses for a
// popup). It carries no logic of its own: the BrowserWindow fills it from WebView::Autocomplete results, moves
// the highlight on Up/Down, and reads the pick on Enter or a click. A click posts kMsgOmniChosen (with "row")
// back to the window that owns it.
//
// It runs on its own looper, so BrowserWindow reaches it only through the locking helpers below.
class SuggestionWindow final : public BWindow {
public:
    explicit SuggestionWindow(BMessenger target);

    // Replace the rows and show the panel at a screen rectangle (the location field's on-screen frame); an empty
    // list hides it. disps are the primary lines, subs the dimmed secondary lines (either may be empty per row).
    void update(Vector<BString> const& disps, Vector<BString> const& subs, BRect screen_frame);
    void close_panel();

    void move_selection(int direction); // +1 down, -1 up; wraps
    int32 selected_row();               // -1 if none
    int32 row_count();
    bool is_showing();

private:
    virtual void MessageReceived(BMessage*) override;

    BMessenger m_target;
    BListView* m_list { nullptr };
};

}

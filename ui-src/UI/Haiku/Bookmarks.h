/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

#include <AK/Vector.h>
#include <UI/Haiku/Messages.h>

#include <String.h>

class BMessage;

namespace Ladybird {

// Private BMessage codes for the bookmarks feature. Third four_cc char is this track's namespace byte 'O'; no
// other byte is used. See UI/Haiku/Messages.h for the shared kMsgCmd* codes this feature handles.
enum : uint32 {
    // Core -> BrowserWindow: the whole bookmark tree (flat arrays "id"/"title"/"url"/"is_folder"/"depth", one
    // entry per index, pre-order) plus "bar_visible" bool (the persisted Show-Bookmarks-Bar setting).
    kMsgBookmarksChanged = four_cc('l', 'b', 'O', 'c'),
    // A bookmarks-bar button -> BrowserWindow: navigate the current tab. "url" string.
    kMsgBookmarkBarClicked = four_cc('l', 'b', 'O', 'k'),
    // The bar's overflow button -> the bar itself: open the overflow pop-up.
    kMsgBookmarkBarOverflow = four_cc('l', 'b', 'O', 'v'),
    // Add dialog (Cmd+D) -> BrowserWindow: create a bookmark. "url" string, "title" string.
    kMsgBookmarkAddConfirmed = four_cc('l', 'b', 'O', 'a'),
    // Edit dialog (rename from the manager) -> BrowserWindow: update a bookmark. "id"/"url"/"title" strings.
    kMsgBookmarkEditConfirmed = four_cc('l', 'b', 'O', 'e'),
    // Manager -> BrowserWindow: open a bookmark in the current tab. "url" string.
    kMsgBookmarkOpen = four_cc('l', 'b', 'O', 'o'),
    // Manager -> BrowserWindow: delete an item. "id" string.
    kMsgBookmarkRemove = four_cc('l', 'b', 'O', 'd'),
    // Manager -> BrowserWindow: the manage window closed; clear the kept messenger.
    kMsgBookmarkManagerClosed = four_cc('l', 'b', 'O', 'w'),
    // BrowserWindow -> manager: refreshed tree, same flat-array layout as kMsgBookmarksChanged.
    kMsgBookmarkManagerRefresh = four_cc('l', 'b', 'O', 'f'),
};

// One row of the serialized bookmark tree, as the window side sees it. Pre-order; `depth` 0 is a root item.
struct BookmarkEntry {
    BString id;
    BString title;
    BString url; // empty for a folder
    bool is_folder { false };
    int32 depth { 0 };
};

// Window-side [W] (de)serialization of the flat-array wire form used by kMsgBookmarksChanged / *Refresh.
void parse_bookmark_entries(BMessage const& message, AK::Vector<BookmarkEntry>& out);
void serialize_entries_into(BMessage& message, AK::Vector<BookmarkEntry> const& entries);

// Core-thread [C] bridge over the UI-owned BookmarkStore (the single Bookmarks.json store; moved out of
// LibWebView into the UI at upstream 2026.51.1, reached through Application::bookmark_store()). Each must run on the
// Core thread, i.e. inside an Application::post_to_core() closure.
void serialize_bookmarks_into(BMessage& message); // fills the flat arrays + "bar_visible" from the live store
void bookmark_add(BString url, BString title);
void bookmark_edit(BString id, BString url, BString title);
void bookmark_remove(BString id);
void set_bookmarks_bar_visible(bool);

}

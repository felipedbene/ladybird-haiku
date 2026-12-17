/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <UI/Haiku/Bookmarks.h>

#include <AK/Optional.h>
#include <AK/Span.h>
#include <AK/String.h>
#include <AK/StringView.h>
#include <LibURL/Parser.h>
#include <LibURL/URL.h>
#include <LibWebView/Application.h>
#include <LibWebView/Settings.h>
#include <UI/Haiku/Application.h>
#include <UI/Haiku/BookmarkStore.h>

#include <Message.h>
#include <String.h>

namespace Ladybird {

// ---- Window side [W]: the flat-array wire form shared by the bar and the manager. ----

void parse_bookmark_entries(BMessage const& message, AK::Vector<BookmarkEntry>& out)
{
    out.clear();

    type_code type = B_STRING_TYPE;
    int32 count = 0;
    if (message.GetInfo("id", &type, &count) != B_OK)
        return;

    for (int32 i = 0; i < count; ++i) {
        BookmarkEntry entry;
        char const* value = nullptr;
        if (message.FindString("id", i, &value) == B_OK)
            entry.id = value;
        if (message.FindString("title", i, &value) == B_OK)
            entry.title = value;
        if (message.FindString("url", i, &value) == B_OK)
            entry.url = value;
        bool is_folder = false;
        message.FindBool("is_folder", i, &is_folder);
        entry.is_folder = is_folder;
        int32 depth = 0;
        message.FindInt32("depth", i, &depth);
        entry.depth = depth;
        out.append(entry);
    }
}

void serialize_entries_into(BMessage& message, AK::Vector<BookmarkEntry> const& entries)
{
    for (auto const& entry : entries) {
        message.AddString("id", entry.id);
        message.AddString("title", entry.title);
        message.AddString("url", entry.url);
        message.AddBool("is_folder", entry.is_folder);
        message.AddInt32("depth", entry.depth);
    }
}

// ---- Core side [C]: over the UI-owned BookmarkStore (Application::bookmark_store()). ----

namespace {

BString to_bstring(StringView view)
{
    return BString(view.characters_without_null_termination(), static_cast<int32>(view.length()));
}

StringView to_stringview(BString const& string)
{
    return StringView { string.String(), static_cast<size_t>(string.Length()) };
}

Optional<String> optional_title(BString const& title)
{
    if (title.Length() == 0)
        return {};
    auto utf8 = String::from_utf8(to_stringview(title));
    if (utf8.is_error())
        return {};
    return utf8.release_value();
}

void serialize_items(BMessage& message, ReadonlySpan<BookmarkItem> items, int32 depth)
{
    for (auto const& item : items) {
        message.AddString("id", to_bstring(item.id.bytes_as_string_view()));

        if (item.is_bookmark()) {
            auto const& bookmark = item.bookmark();
            message.AddString("title", bookmark.title.has_value() ? to_bstring(bookmark.title->bytes_as_string_view()) : BString());
            message.AddString("url", to_bstring(bookmark.url.serialize().bytes_as_string_view()));
            message.AddBool("is_folder", false);
            message.AddInt32("depth", depth);
        } else {
            auto const& folder = item.folder();
            message.AddString("title", folder.title.has_value() ? to_bstring(folder.title->bytes_as_string_view()) : BString());
            message.AddString("url", BString());
            message.AddBool("is_folder", true);
            message.AddInt32("depth", depth);
            serialize_items(message, folder.children, depth + 1);
        }
    }
}

}

void serialize_bookmarks_into(BMessage& message)
{
    serialize_items(message, Application::bookmark_store().root_items(), 0);
    message.AddBool("bar_visible", WebView::Application::settings().appearance().show_bookmarks_bar);
}

void bookmark_add(BString url, BString title)
{
    auto parsed = URL::Parser::basic_parse(to_stringview(url));
    if (!parsed.has_value())
        return;
    Application::bookmark_store().add_bookmark(parsed.release_value(), optional_title(title), {});
}

void bookmark_edit(BString id, BString url, BString title)
{
    auto parsed = URL::Parser::basic_parse(to_stringview(url));
    if (!parsed.has_value())
        return;
    // edit_bookmark gained a required favicon_hash parameter at the tag; pass {} to keep the existing favicon.
    Application::bookmark_store().edit_bookmark(to_stringview(id), parsed.release_value(), optional_title(title), {});
}

void bookmark_remove(BString id)
{
    Application::bookmark_store().remove_item(to_stringview(id));
}

void set_bookmarks_bar_visible(bool visible)
{
    auto appearance = WebView::Application::settings().appearance();
    appearance.show_bookmarks_bar = visible;
    WebView::Application::settings().set_appearance(appearance);
}

}

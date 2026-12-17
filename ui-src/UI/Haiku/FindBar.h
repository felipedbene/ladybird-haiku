/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

#include <AK/ByteString.h>
#include <AK/Types.h>

#include <UI/Haiku/Messages.h>

#include <View.h>

class BButton;
class BCheckBox;
class BStringView;
class BTextControl;

namespace Ladybird {

// Private find-bar message codes. Track namespace byte 'I' (issue #7, "find in page").
enum : uint32 {
    kMsgFindQueryChanged = four_cc('l', 'b', 'I', 'q'), // text field edited or Match case toggled
    kMsgFindClose = four_cc('l', 'b', 'I', 'x'),        // close button or Escape
    kMsgFindResult = four_cc('l', 'b', 'I', 'r'),       // Core -> window: "has" bool, "current"/"total" int64
};

// The find-in-page bar: a horizontal strip the BrowserWindow shows beneath its toolbar (window thread only). It
// holds no engine state; every edit posts a message to the window, which drives the current tab's WebViewBridge on
// the Core thread, and the window pushes match counts back in through update_result().
// Mirrors UI/Qt/FindInPageWidget: query field, "n of m" count, previous/next, Match case, close; Escape closes.
class FindBar final : public BView {
public:
    FindBar();
    virtual ~FindBar() override = default;

    virtual void AttachedToWindow() override;

    ByteString query() const;
    bool match_case() const;

    void set_query(ByteString const&);
    void set_match_case(bool);
    void focus_field();                                       // focus the text field and select its contents
    void update_result(bool has_count, i64 current_index, i64 total); // from on_find_in_page via the window

private:
    BTextControl* m_text { nullptr };
    BStringView* m_result { nullptr };
    BButton* m_previous { nullptr };
    BButton* m_next { nullptr };
    BCheckBox* m_match_case { nullptr };
    BButton* m_close { nullptr };
};

}

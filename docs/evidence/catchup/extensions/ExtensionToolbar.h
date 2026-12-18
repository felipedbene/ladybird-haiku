/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

#include <AK/ByteString.h>

#include <View.h>

class BMessage;

namespace Ladybird {

// The extensions area of the toolbar (issue #51). [W] only: a horizontal strip of one button per loaded
// browser-action extension, rebuilt from a kMsgExtListChanged message the Core thread sends whenever the set of
// loaded extensions changes. A click posts kMsgExtButtonClicked with the extension id to the window, which hands
// it to Application::extension_button_clicked() on the Core thread (that opens the extension's popup, or fires its
// onClicked). The strip hides itself when no extension has a toolbar button, so an image with no extensions shows
// no empty gap.
class ExtensionToolbar final : public BView {
public:
    ExtensionToolbar();
    virtual ~ExtensionToolbar() override;

    virtual void AttachedToWindow() override;

    // Rebuild the buttons from a kMsgExtListChanged payload. [W].
    void apply_list(BMessage const& list);

private:
    void clear_buttons();
};

}

/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

#include <UI/Haiku/Messages.h>

namespace Ladybird {

// BMessage codes for the WebExtensions UI (issue #51). Private to the extensions track; namespace byte 'e'
// (coordination rule 2 in Messages.h: one namespace byte per track so the four-cc codes never collide with
// another group's). Core -> window messages carry plain data only; window -> Core requests are closures handed
// to Application::post_to_core(), never BMessages.
enum : uint32 {
    // Core -> BrowserWindow: rebuild the extensions toolbar from the loaded browser-action extensions.
    // repeated "id"/"name" string, "hasPopup"/"hasOptions" bool, "iw"/"ih" int32 and "icon" raw RGBA32 per entry.
    kMsgExtListChanged = four_cc('l', 'b', 'e', 'L'),
    // Core -> active window: let the user pick a packed extension (.xpi) to install.
    kMsgExtChooseInstall = four_cc('l', 'b', 'e', 'C'),
    // Core -> active window: confirm an install. "request" u64, "title"/"version"/"intro"/"body"/"notice" string,
    // "signed"/"update" bool.
    kMsgExtInstallPrompt = four_cc('l', 'b', 'e', 'I'),
    // Core -> active window: confirm granting optional permissions. "request" u64, "title"/"body" string.
    kMsgExtPermPrompt = four_cc('l', 'b', 'e', 'P'),
    // Core -> active window: tell the user what became of an install or change. "title"/"text" string.
    kMsgExtNotice = four_cc('l', 'b', 'e', 'N'),

    // BrowserWindow-internal (the extensions toolbar and its dialogs).
    kMsgExtButtonClicked = four_cc('l', 'b', 'e', 'b'),   // ExtensionToolbar -> window: "id" string
    kMsgExtOpenOptions = four_cc('l', 'b', 'e', 'o'),     // ExtensionToolbar -> window: "id" string
    kMsgExtInstallPicked = four_cc('l', 'b', 'e', 'f'),   // BFilePanel reply to window on OK ("refs"); B_CANCEL on cancel
    kMsgExtInstallReply = four_cc('l', 'b', 'e', 'i'),    // BAlert reply: "request" u64, "which" int32 (1 = Add)
    kMsgExtPermReply = four_cc('l', 'b', 'e', 'p'),       // BAlert reply: "request" u64, "which" int32 (1 = Allow)
    kMsgExtMenuInstall = four_cc('l', 'b', 'e', 'M'),     // menu / context menu: begin install-from-file flow
    kMsgExtMenuManage = four_cc('l', 'b', 'e', 'm'),      // menu / context menu: open about:extensions

    // Core -> extension popup window: resize to fit its content. "w"/"h" int32 (CSS pixels).
    kMsgExtPopupResize = four_cc('l', 'b', 'e', 'r'),
    // Core -> extension popup window: close now (the engine closed the popup page).
    kMsgExtPopupClose = four_cc('l', 'b', 'e', 'x'),
};

}

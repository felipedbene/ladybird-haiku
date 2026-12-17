/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

#include <UI/Haiku/Messages.h>

namespace Ladybird {

// Private BMessage codes for the DevTools / view-source / console track (issue #7). Every code here uses this
// track's namespace byte 'Y' (four_cc('l', 'b', 'Y', ...)) so it cannot collide with another feature's codes.
// The shared kMsgCmdViewSource / kMsgCmdToggleDevTools / kMsgCmdShowConsole commands live in Messages.h; these
// are the follow-up messages this feature exchanges between the Core thread, the BrowserWindow and its console.
enum : uint32 {
    // Core (Tab) -> BrowserWindow
    kMsgConsoleMessage = four_cc('l', 'b', 'Y', 'm'), // "tab" u64, "level" string, "text" string
    kMsgConsoleResult = four_cc('l', 'b', 'Y', 'r'),  // "tab" u64, "text" string (evaluated-expression result)

    // Core (Application) -> BrowserWindow
    kMsgDevToolsStatus = four_cc('l', 'b', 'Y', 'd'), // "enabled" bool + "port" int32, or "error" string

    // BrowserWindow -> ConsoleWindow
    kMsgConsoleAppend = four_cc('l', 'b', 'Y', 'a'),  // "kind" int32 (0 log, 1 result, 2 input echo), "level"/"text" strings
    kMsgConsoleReset = four_cc('l', 'b', 'Y', 'x'),   // "title" string: clear the log and set the subtitle to a tab's URL

    // ConsoleWindow -> BrowserWindow
    kMsgConsoleInput = four_cc('l', 'b', 'Y', 'i'),   // "text" string: a line typed at the console prompt

    // ConsoleWindow-internal (the prompt's Enter filter -> the console looper)
    kMsgConsoleSubmit = four_cc('l', 'b', 'Y', 's'),  // no fields; read the prompt field and submit it
};

}

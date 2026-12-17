/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

#include <AK/Types.h>

#include <Messenger.h>
#include <SupportDefs.h>

class BFilePanel;
class BMessage;
class BRefFilter;

namespace Ladybird {

// JavaScript dialogs and the quit confirmation. [W] only. Every panel is asynchronous: it replies to `target` with a
// BMessage (kMsgAlertClosed, kMsgConfirmClosed, kMsgPromptClosed, kMsgQuitConfirmed) and deletes itself; nothing
// ever blocks a looper waiting for the user. Each returns a messenger to the panel so it can be taken down early.
BMessenger show_alert(BMessenger target, u64 tab_id, u64 dialog_id, char const* origin, char const* message);
BMessenger show_confirm(BMessenger target, u64 tab_id, u64 dialog_id, char const* origin, char const* message);
BMessenger show_geolocation(BMessenger target, u64 tab_id, u64 dialog_id, char const* origin, char const* message);
BMessenger show_prompt(BMessenger target, u64 tab_id, u64 dialog_id, char const* origin, char const* message, char const* default_text);
BMessenger show_color_picker(BMessenger target, u64 tab_id, u64 picker_id, uint8 r, uint8 g, uint8 b);
void show_quit_confirmation(BMessenger target, char const* reason);

// A native <input type=file> picker: a BFilePanel targeting `target`, which replies with kMsgFilePicked (the
// chosen entry_refs) or B_CANCEL. The caller owns both returned pointers and deletes them once the panel has
// replied. `request` carries "multiple" (bool) and the accept list as "ext"/"mime" strings and "cat" int32s.
struct FilePicker {
    BFilePanel* panel { nullptr };
    BRefFilter* filter { nullptr };
};
FilePicker show_file_picker(BMessenger target, BMessage const& request);

}

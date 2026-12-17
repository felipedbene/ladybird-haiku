/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <AK/StringView.h>
#include <AK/Utf8View.h>
#include <UI/Haiku/KeyMapping.h>

#include <InterfaceDefs.h>
#include <View.h> // B_MOUSE_BUTTON, B_PRIMARY_MOUSE_BUTTON (headers/os/interface/View.h:19-25)

namespace Ladybird {

using namespace Web::UIEvents;

HaikuKey key_for_haiku_key_code(int32 key)
{
    switch (key) {
    case 0x01: return { Key_Escape };
    case 0x02: return { Key_F1 };
    case 0x03: return { Key_F2 };
    case 0x04: return { Key_F3 };
    case 0x05: return { Key_F4 };
    case 0x06: return { Key_F5 };
    case 0x07: return { Key_F6 };
    case 0x08: return { Key_F7 };
    case 0x09: return { Key_F8 };
    case 0x0a: return { Key_F9 };
    case 0x0b: return { Key_F10 };
    case 0x0c: return { Key_F11 };
    case 0x0d: return { Key_F12 };
    case 0x0e: return { Key_PrintScreen };
    case 0x0f: return { Key_ScrollLock };
    case 0x10: return { Key_PauseBreak };
    case 0x1e: return { Key_Backspace };
    case 0x1f: return { Key_Insert };
    case 0x20: return { Key_Home };
    case 0x21: return { Key_PageUp };
    case 0x22: return { Key_NumLock };
    case 0x26: return { Key_Tab };
    case 0x34: return { Key_Delete };
    case 0x35: return { Key_End };
    case 0x36: return { Key_PageDown };
    case 0x3b: return { Key_CapsLock };
    case 0x47: return { Key_Return };
    case 0x57: return { Key_Up };
    case 0x5e: return { Key_Space };
    case 0x61: return { Key_Left };
    case 0x62: return { Key_Down };
    case 0x63: return { Key_Right };
    case 0x68: return { Key_Menu };
    case 0x7e: return { Key_SysRq };
    case 0x7f: return { Key_PauseBreak };
    case 0x5b: return { Key_Return, true }; // keypad Enter
    // The remaining keypad keys resolve from the produced byte: NumLock decides digit versus navigation
    // (for example 0x37 yields B_HOME or '7').
    case 0x23: case 0x24: case 0x25: case 0x3a:
    case 0x37: case 0x38: case 0x39: case 0x48: case 0x49: case 0x4a:
    case 0x58: case 0x59: case 0x5a: case 0x64: case 0x65: case 0x6a:
        return { Key_Invalid, true };
    default:
        return {};
    }
}

KeyCode key_for_haiku_navigation_byte(u8 byte)
{
    switch (byte) {
    case B_HOME: return Key_Home;
    case B_END: return Key_End;
    case B_INSERT: return Key_Insert;
    case B_BACKSPACE: return Key_Backspace;
    case B_TAB: return Key_Tab;
    case B_RETURN: return Key_Return;
    case B_PAGE_UP: return Key_PageUp;
    case B_PAGE_DOWN: return Key_PageDown;
    case B_ESCAPE: return Key_Escape;
    case B_LEFT_ARROW: return Key_Left;
    case B_RIGHT_ARROW: return Key_Right;
    case B_UP_ARROW: return Key_Up;
    case B_DOWN_ARROW: return Key_Down;
    case B_SPACE: return Key_Space;
    case B_DELETE: return Key_Delete;
    default: return Key_Invalid;
    }
}

// Command sits on the PC Alt key, so it maps to Mod_Alt; that makes Command+Left/Right history traversal through
// LibWebView's non-mac Alt+arrow handling (ViewImplementation.cpp:881-913). Left Option is the Windows key, hence
// Mod_Super. Right Option is AltGr: it composes characters and is not reported, or pages would see a modifier held
// while the user types '@' on international layouts.
KeyModifier web_modifiers_from_haiku(uint32 modifiers)
{
    auto result = Mod_None;
    if (modifiers & B_SHIFT_KEY)
        result |= Mod_Shift;
    if (modifiers & B_CONTROL_KEY)
        result |= Mod_Ctrl;
    if (modifiers & B_COMMAND_KEY)
        result |= Mod_Alt;
    if (modifiers & B_LEFT_OPTION_KEY)
        result |= Mod_Super;
    return result;
}

MouseButton web_buttons_from_haiku(uint32 buttons)
{
    auto result = MouseButton::None;
    if (buttons & B_PRIMARY_MOUSE_BUTTON)
        result |= MouseButton::Primary;
    if (buttons & B_SECONDARY_MOUSE_BUTTON)
        result |= MouseButton::Secondary;
    if (buttons & B_TERTIARY_MOUSE_BUTTON)
        result |= MouseButton::Middle;
    if (buttons & B_MOUSE_BUTTON(4))
        result |= MouseButton::Backward;
    if (buttons & B_MOUSE_BUTTON(5))
        result |= MouseButton::Forward;
    return result;
}

MouseButton web_button_from_changed_bits(uint32 changed)
{
    for (uint32 bit = 1; bit <= B_MOUSE_BUTTON(5); bit <<= 1) {
        if (changed & bit)
            return web_buttons_from_haiku(bit);
    }
    return MouseButton::None;
}

// What Qt reports as event text (UI/Qt/WebContentView.cpp:1838-1840): printable characters plus these controls.
static bool is_text_code_point(u32 code_point)
{
    return (code_point >= 0x20 && code_point != 0x7f) || code_point == '\b' || code_point == '\t' || code_point == '\n'
        || code_point == 0x1b || code_point == 0x7f;
}

MappedKey map_key_event(bool is_key_down, int32 key, int32 raw_char, uint32 haiku_modifiers, char const* bytes, int32 num_bytes)
{
    u32 code_point = 0;
    if (bytes && num_bytes > 0) {
        Utf8View utf8 { StringView { bytes, static_cast<size_t>(num_bytes) } };
        if (utf8.validate() && !utf8.is_empty())
            code_point = *utf8.begin();
    }
    auto control_held = (haiku_modifiers & B_CONTROL_KEY) != 0;

    // key 0 is not a physical key; the remote stream reports it when a client sends no key code.
    auto mapped = key > 0 ? key_for_haiku_key_code(key) : HaikuKey {};
    auto key_code = mapped.key;
    if (key_code == Key_Invalid && code_point != 0) {
        if (code_point >= 0x20 && code_point != 0x7f)
            key_code = code_point_to_key_code(code_point); // the produced character, as Qt does (Shift+1 -> '!')
        else if (!control_held)
            key_code = key_for_haiku_navigation_byte(static_cast<u8>(code_point));
    }
    if (key_code == Key_Invalid && raw_char > 0)
        key_code = code_point_to_key_code(static_cast<u32>(raw_char)); // Ctrl+A: bytes 0x01, raw_char 'a'
    if (key_code == Key_Invalid && control_held && code_point >= 0x01 && code_point <= 0x1a)
        key_code = code_point_to_key_code('a' + code_point - 1); // no raw_char from the client

    if (!is_text_code_point(code_point) || (control_held && code_point < 0x20 && code_point != '\b' && code_point != '\t' && code_point != '\n'))
        code_point = 0;
    if (key_code == Key_Return)
        code_point = '\n'; // consistent across Enter and keypad Enter, as Qt (cpp:1848-1851)

    auto modifiers = web_modifiers_from_haiku(haiku_modifiers);
    if (mapped.is_keypad)
        modifiers |= Mod_Keypad;

    MappedKey result;
    result.key = key_code;
    result.modifiers = modifiers;
    result.code_point = code_point;
    // Command and Control combinations never insert text: BWindow has already run the Command shortcuts, and
    // what is left are web shortcuts.
    result.should_insert_text = is_key_down && code_point != 0 && (haiku_modifiers & (B_COMMAND_KEY | B_CONTROL_KEY)) == 0;
    return result;
}

}

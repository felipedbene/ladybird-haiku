/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

#include <AK/Types.h>
#include <LibWebCommon/UIEvents/KeyCode.h>
#include <LibWebCommon/UIEvents/MouseButton.h>

#include <SupportDefs.h>

namespace Ladybird {

// Pure functions, callable on any thread: Haiku input -> Web input vocabulary.

struct HaikuKey {
    Web::UIEvents::KeyCode key { Web::UIEvents::Key_Invalid };
    bool is_keypad { false };
};

// Physical Haiku key codes (the raw numbering in src/data/keymaps/US-International.keymap).
HaikuKey key_for_haiku_key_code(int32 key);

// Navigation/control bytes Haiku produces (headers/os/interface/InterfaceDefs.h:46-80). Only meaningful without
// Control held, because Ctrl+A..Z alias 0x01..0x1a.
Web::UIEvents::KeyCode key_for_haiku_navigation_byte(u8);

Web::UIEvents::KeyModifier web_modifiers_from_haiku(uint32 haiku_modifiers);
Web::UIEvents::MouseButton web_buttons_from_haiku(uint32 haiku_buttons);
// The single button that changed, lowest first; Web buttons are one bit each (MouseButton.h:15-22).
Web::UIEvents::MouseButton web_button_from_changed_bits(uint32 changed);

struct MappedKey {
    Web::UIEvents::KeyCode key { Web::UIEvents::Key_Invalid };
    Web::UIEvents::KeyModifier modifiers { Web::UIEvents::Mod_None };
    u32 code_point { 0 };
    bool should_insert_text { false };
};

// key: the "key" field or -1 when absent (the remote-desktop stream only adds it when the client sent it,
// RemoteEventStream.cpp:198-205). raw_char: likewise, 0 when absent. bytes: the produced UTF-8.
MappedKey map_key_event(bool is_key_down, int32 key, int32 raw_char, uint32 haiku_modifiers, char const* bytes, int32 num_bytes);

}

/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

#include <SupportDefs.h>

namespace Ladybird {

// Four-character BMessage codes, built without multi-character literals: Ladybird compiles with clang -Werror,
// and clang's -Wmultichar is on by default (Haiku's own tree passes -Wno-multichar for this reason). The values
// are identical to the four-character literals they replace.
constexpr uint32 four_cc(char a, char b, char c, char d)
{
    return (static_cast<uint32>(static_cast<unsigned char>(a)) << 24)
        | (static_cast<uint32>(static_cast<unsigned char>(b)) << 16)
        | (static_cast<uint32>(static_cast<unsigned char>(c)) << 8)
        | static_cast<uint32>(static_cast<unsigned char>(d));
}

// Which of the engine's prebuilt context menus a kMsgShowContextMenu describes. Kept in step with
// Tab::context_menu_for() and ViewImplementation's five context-menu accessors.
enum class ContextMenuKind : uint32 {
    Page,
    Link,
    SelectedTextLink,
    Image,
    Media,
};

// BMessage codes exchanged between the Core thread and BLooper threads.
// Core -> window messages carry plain data only (ids, strings, flags); window -> Core
// requests never travel as BMessages, they are closures handed to Application::post_to_core().
enum : uint32 {
    // Core -> BrowserWindow
    kMsgTabAdded = four_cc('l', 'b', 'T', 'A'),       // "tab" u64, "view" u64, "surface" pointer (one adopted ref)
    kMsgTabRemoved = four_cc('l', 'b', 'T', 'R'),     // "tab" u64
    kMsgTabActivated = four_cc('l', 'b', 'T', 'V'),   // "tab" u64, optional "activate_window" bool
    kMsgTabTitle = four_cc('l', 'b', 'T', 'T'),       // "tab" u64, "title" string
    kMsgTabUrl = four_cc('l', 'b', 'T', 'U'),         // "tab" u64, "url" string
    kMsgTabNavState = four_cc('l', 'b', 'T', 'N'),    // "tab" u64, "back" bool, "forward" bool
    kMsgTabLoading = four_cc('l', 'b', 'T', 'L'),     // "tab" u64, "loading" bool
    kMsgTabCrash = four_cc('l', 'b', 'T', 'C'),       // "tab" u64, "active" bool, "url" string (when active)
    kMsgCloseWindowNow = four_cc('l', 'b', 'C', 'W'), // no fields
    kMsgShowAlert = four_cc('l', 'b', 'D', 'A'),      // "tab" u64, "dialog" u64, "origin" string, "message" string
    kMsgShowConfirm = four_cc('l', 'b', 'D', 'C'),    // same fields as kMsgShowAlert
    kMsgShowPrompt = four_cc('l', 'b', 'D', 'P'),     // same, plus "default" string
    kMsgDismissDialogs = four_cc('l', 'b', 'D', 'X'), // "tab" u64, "dialog" u64
    kMsgConfirmQuit = four_cc('l', 'b', 'C', 'Q'),    // "reason" string; downloads would be lost
    kMsgShowFilePicker = four_cc('l', 'b', 'D', 'F'), // "tab" u64, "picker" u64, "multiple" bool; accept as "ext"/"mime" strings, "cat" int32s
    kMsgShowSelectDropdown = four_cc('l', 'b', 'S', 'd'), // "tab" u64, "x"/"y"/"min_width"/"count" int32, repeated "kind"/"label"/"opt_id"/"selected"/"disabled"
    kMsgShowColorPicker = four_cc('l', 'b', 'K', 'p'),   // "tab" u64, "picker" u64, "r"/"g"/"b" int32 (sRGB 0-255)
    kMsgDismissColorPicker = four_cc('l', 'b', 'K', 'd'), // "tab" u64, "picker" u64
    kMsgShowContextMenu = four_cc('l', 'b', 'X', 'M'), // "tab" u64, "kind" int32, "x"/"y" int32, "menu" message
    kMsgEnterFullscreen = four_cc('l', 'b', 'F', 's'), // "tab" u64; Element.requestFullscreen()
    kMsgExitFullscreen = four_cc('l', 'b', 'F', 'e'),  // "tab" u64; exitFullscreen()/Esc (engine-initiated)
    kMsgThemeColor = four_cc('l', 'b', 'u', 'C'),      // "tab" u64, "has" bool, "r"/"g"/"b" int32 (page theme-color)
    kMsgExternalUrl = four_cc('l', 'b', 'u', 'E'),     // "tab" u64, "req" u64, "url"/"scheme"/"app"/"initiator" string

    // BrowserWindow-internal (controls, shortcuts, dialog replies)
    kMsgBack = four_cc('l', 'b', 'B', 'k'),
    kMsgForward = four_cc('l', 'b', 'F', 'w'),
    kMsgReloadOrStop = four_cc('l', 'b', 'R', 'l'),
    kMsgNewTab = four_cc('l', 'b', 'N', 'T'),
    kMsgCloseCurrentTab = four_cc('l', 'b', 'C', 'T'),
    kMsgCloseTab = four_cc('l', 'b', 'C', 't'),       // "tab" u64 (tab strip close glyph)
    kMsgSelectTab = four_cc('l', 'b', 'S', 'T'),      // "tab" u64
    kMsgFocusLocation = four_cc('l', 'b', 'F', 'L'),
    kMsgNavigate = four_cc('l', 'b', 'N', 'v'),       // "text" string, from the location field's Enter filter
    kMsgAlertClosed = four_cc('l', 'b', 'A', 'c'),    // "tab" u64, "dialog" u64
    kMsgConfirmClosed = four_cc('l', 'b', 'C', 'c'),  // "tab" u64, "dialog" u64, "which" int32 (BAlert button index)
    kMsgPromptClosed = four_cc('l', 'b', 'P', 'c'),   // "tab" u64, "dialog" u64, "accepted" bool, "text" string
    kMsgGeolocationClosed = four_cc('l', 'b', 'G', 'c'), // "tab" u64, "dialog" u64, "which" int32 (0 Deny, 1 Allow)
    kMsgQuitConfirmed = four_cc('l', 'b', 'Q', 'c'),  // "which" int32
    kMsgFilePicked = four_cc('l', 'b', 'F', 'p'),     // BFilePanel reply to [W]: "refs" entry_refs on OK (B_CANCEL on cancel)
    kMsgDismissFilePicker = four_cc('l', 'b', 'D', 'f'), // "tab" u64, "picker" u64: Core resolved the picker (tab closing)
    kMsgColorPickerChanged = four_cc('l', 'b', 'K', 'u'), // "tab" u64, "picker" u64, "r"/"g"/"b" int32 (live)
    kMsgColorPickerClosed = four_cc('l', 'b', 'K', 'c'),  // "tab" u64, "picker" u64, "accepted" bool, "r"/"g"/"b" int32
    kMsgContextMenuAction = four_cc('l', 'b', 'x', 'm'), // BPopUpMenu item message; "index" int32

    // Core -> PageView (through PresentSurface's messenger)
    kMsgFrameReady = four_cc('l', 'b', 'F', 'r'),
    kMsgCursorChanged = four_cc('l', 'b', 'C', 'u'),
    kMsgUnhandledKey = four_cc('l', 'b', 'U', 'k'),   // the original B_KEY_DOWN fields ("bytes", "modifiers", ...), re-coded
    // Link-hover URL preview and tooltips (issue #7 P2, 'u' namespace). Core -> PageView via the surface messenger.
    kMsgLinkHover = four_cc('l', 'b', 'u', 'H'),      // "url" string
    kMsgLinkUnhover = four_cc('l', 'b', 'u', 'h'),    // no fields
    kMsgTooltipShow = four_cc('l', 'b', 'u', 'T'),    // "text" string
    kMsgTooltipHide = four_cc('l', 'b', 'u', 't'),    // no fields

    // Shared browser commands (issue #7 P1/P2). One definition here; the menu bar sends them, the feature that
    // owns each one handles it in BrowserWindow::MessageReceived. No payload unless noted.
    kMsgCmdNewWindow = four_cc('l', 'b', 'm', 'W'),
    kMsgCmdFindInPage = four_cc('l', 'b', 'm', 'F'),
    kMsgCmdFindNext = four_cc('l', 'b', 'm', 'N'),
    kMsgCmdFindPrevious = four_cc('l', 'b', 'm', 'P'),
    kMsgCmdZoomIn = four_cc('l', 'b', 'm', '+'),
    kMsgCmdZoomOut = four_cc('l', 'b', 'm', '-'),
    kMsgCmdZoomReset = four_cc('l', 'b', 'm', '0'),
    kMsgCmdShowDownloads = four_cc('l', 'b', 'm', 'D'),
    kMsgCmdShowHistory = four_cc('l', 'b', 'm', 'H'),
    kMsgCmdAddBookmark = four_cc('l', 'b', 'm', 'B'),
    kMsgCmdShowBookmarks = four_cc('l', 'b', 'm', 'b'),
    kMsgCmdToggleBookmarksBar = four_cc('l', 'b', 'm', 't'),
    kMsgCmdShowSettings = four_cc('l', 'b', 'm', 'S'),
    kMsgCmdPrint = four_cc('l', 'b', 'm', 'p'),
    kMsgCmdViewSource = four_cc('l', 'b', 'm', 'v'),
    kMsgCmdToggleDevTools = four_cc('l', 'b', 'm', 'd'),
    kMsgCmdShowConsole = four_cc('l', 'b', 'm', 'c'),
    kMsgCmdReopenClosedTab = four_cc('l', 'b', 'm', 'R'),
    kMsgCmdNewPrivateWindow = four_cc('l', 'b', 'm', 'I'),
    kMsgCmdSiteInfo = four_cc('l', 'b', 'm', 'i'),
    kMsgCmdAbout = four_cc('l', 'b', 'm', 'A'),

    // Tab strip indicators (issue #7) and the tab strip new-tab button (issue #6). Namespace byte 'Z'.
    kMsgTabFavicon = four_cc('l', 'b', 'Z', 'f'),    // "tab" u64, "has" bool; when has: "w"/"h" int32, "bits" raw BGRA32
    kMsgTabAudio = four_cc('l', 'b', 'Z', 'a'),      // "tab" u64, "playing" bool, "muted" bool
    kMsgToggleTabMute = four_cc('l', 'b', 'Z', 'm'), // "tab" u64 (tab strip speaker glyph)
    kMsgTabStripThrob = four_cc('l', 'b', 'Z', 't'), // TabStrip-internal: spinner animation pulse

    // History track (issue #7): back/forward session-history menus. Private codes, namespace byte 'H'.
    kMsgNavMenuRequest = four_cc('l', 'b', 'H', 'r'), // NavButton -> window: "direction" int32 (-1 back, +1 fwd), "x"/"y" float (screen)
    kMsgNavLongPress = four_cc('l', 'b', 'H', 'L'),   // NavButton-internal: long-press timer fired
    kMsgHistoryMenu = four_cc('l', 'b', 'H', 'm'),    // Tab -> window: "direction" int32, "x"/"y" float, repeated "item" {"step" int32, "label" string}
    kMsgHistoryMenuPick = four_cc('l', 'b', 'H', 'p'), // BPopUpMenu item message: "step" int32

    // Omnibox suggestions, security indicator and load progress (issue #7 P2, track 'o'). Private codes;
    // 'o' is this track's namespace byte (coordination rule 2).
    kMsgLocationEdited = four_cc('l', 'b', 'o', 'e'),   // BTextControl modification: the typed location text changed
    kMsgOmniSuggestions = four_cc('l', 'b', 'o', 's'),  // Core -> window: "token" u64, "final" bool, repeated "nav"/"disp"/"sub" strings, "src" int32
    kMsgOmniChosen = four_cc('l', 'b', 'o', 'c'),       // suggestion window -> window: "row" int32 (-1 none)
    kMsgOmniStep = four_cc('l', 'b', 'o', 'm'),         // location filter -> window: "dir" int32 (+1 down / -1 up)
    kMsgOmniDismiss = four_cc('l', 'b', 'o', 'x'),      // location filter -> window: Escape (close dropdown, else restore URL)
    kMsgProgressTick = four_cc('l', 'b', 'o', 't'),     // LoadProgressView self-tick (animation)

    // Profiles track (issue #7 P2). Private codes in this track's namespace byte 'q'; BrowserWindow-internal.
    kMsgShowProfilePrompt = four_cc('l', 'b', 'q', 'p'), // open the "open window in profile" name prompt
    kMsgNewProfileWindow = four_cc('l', 'b', 'q', 'P'),  // ProfilePrompt -> window: "profile" string, launch a new process

    // Tab management (issue #7 P2), private to the tabmgmt track (namespace byte 'a').
    kMsgShowTabMenu = four_cc('l', 'b', 'a', 'M'), // TabStrip -> window: { tab, x, y } screen coords
};

}

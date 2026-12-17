/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

#include <AK/ByteString.h>
#include <AK/Optional.h>
#include <AK/Vector.h>

#include <Bitmap.h>
#include <InterfaceDefs.h>
#include <MessageRunner.h>
#include <View.h>

namespace Ladybird {

// A row of tabs with a close glyph each. [W] only.
//
// Not BTabView, read from the kit's own source: a BTab owns its view and deletes it (src/kits/interface/
// TabView.cpp:92-100), a view cannot be detached (SetView(NULL) is an early return, :241), and there is no per-tab
// close control. Here the window owns the PageViews in a BCardLayout and the strip only owns labels, the same split
// WebPositive's TabManager uses (its own code is MIT-licensed and is not copied here).
//
// The strip owns the tab model and ordering for issue #7 tab management: drag-to-reorder, pinned tabs (compact,
// left, no close box) and tab groups (named, coloured, collapsible). It also draws the per-tab indicators (favicon,
// loading throbber, audio glyph), the active-tab cue and the trailing '+' new-tab button (issues #6, #7). Mouse
// handling and the per-tab context menu are raised here; actions that need the engine are posted to the
// BrowserWindow, which re-resolves them on the Core thread.
class TabStrip final : public BView {
public:
    TabStrip();

    virtual ~TabStrip() override;

    void add_tab(u64 tab_id);
    void remove_tab(u64 tab_id);
    void set_label(u64 tab_id, ByteString label);
    void select(u64 tab_id);
    // Per-tab indicators (issue #7). set_favicon adopts the bitmap; nullptr clears it.
    void set_favicon(u64 tab_id, BBitmap* favicon);
    void set_loading(u64 tab_id, bool loading);
    void set_audio(u64 tab_id, bool playing, bool muted);
    void set_theme_color(Optional<rgb_color> const&); // page theme-color tint, {} clears to the system colour

    // --- Tab management model (issue #7 P2). All window-thread, synchronous. ---
    // Order, in display order (pinned run first), of the tab ids. Used by the window to drive Close Others /
    // Close Tabs to the Right.
    Vector<u64> tab_order() const;
    bool is_pinned(u64 tab_id) const;
    void toggle_pinned(u64 tab_id);           // moves the tab to/from the pinned run and redraws
    void move_tab(u64 tab_id, size_t to_index); // reorder within the same pinned-ness block

    // Groups: a membership set with a name, colour and collapsed flag. Returns the new group id, or -1.
    i32 new_group_from_tab(u64 tab_id);
    void add_tab_to_group(u64 tab_id, i32 group_id);
    void remove_tab_from_group(u64 tab_id);
    void set_group_name(i32 group_id, ByteString name);
    void toggle_group_collapsed(i32 group_id);
    i32 group_of(u64 tab_id) const;           // -1 when ungrouped
    ByteString group_name(i32 group_id) const;
    Vector<i32> group_ids() const;

    virtual void AttachedToWindow() override;
    virtual void MessageReceived(BMessage* message) override;
    virtual void Draw(BRect update_rect) override;
    virtual void FrameResized(float width, float height) override;
    virtual void MouseDown(BPoint where) override;
    virtual void MouseMoved(BPoint where, uint32 code, BMessage const* drag) override;
    virtual void MouseUp(BPoint where) override;
    virtual BSize MinSize() override;
    virtual BSize MaxSize() override;
    virtual BSize PreferredSize() override;

private:
    struct Item {
        u64 tab_id { 0 };
        ByteString label;
        BBitmap* favicon { nullptr }; // owned; deleted in remove_tab/set_favicon/destructor
        bool loading { false };
        bool audio_playing { false };
        bool audio_muted { false };
        bool pinned { false };
        i32 group_id { -1 };
    };

    struct Group {
        i32 id { -1 };
        ByteString name;
        rgb_color color { 0, 0, 0, 255 };
        bool collapsed { false };
    };

    // One drawable slot in the strip: either a single tab (by item index) or a collapsed group's pill.
    struct Slot {
        bool is_group_pill { false };
        size_t item_index { 0 }; // valid when !is_group_pill
        i32 group_id { -1 };     // valid when is_group_pill
        BRect frame;
    };

    float tab_width_for(size_t normal_count, float reserved) const;
    float strip_height() const;
    float new_tab_button_width() const;
    Vector<Slot> build_slots() const;
    Optional<size_t> item_index_of(u64 tab_id) const;
    Group* group(i32 group_id);
    Group const* group(i32 group_id) const;
    void enforce_pinned_invariant();
    BRect favicon_box_for(BRect tab_frame, bool pinned) const;
    BRect close_box_for(BRect tab_frame, bool pinned) const;
    BRect audio_box_for(BRect tab_frame) const;
    BRect new_tab_button_frame(Vector<Slot> const&) const;
    void draw_favicon_area(BRect icon_box, Item const& item);
    void draw_audio_glyph(BRect box, bool muted);
    void update_throbber();

    Vector<Item> m_items;
    Vector<Group> m_groups;
    Optional<u64> m_selected;
    i32 m_next_group_id { 1 };

    BMessageRunner* m_throbber { nullptr };
    int32 m_throb_phase { 0 };
    bool m_has_theme_color { false };
    rgb_color m_theme_color { 0, 0, 0, 255 };

    // Drag-to-reorder state. A press arms it; movement past a threshold starts a drag; release finalises and, if no
    // drag happened, the press is treated as a click (select or close-box).
    bool m_press_active { false };
    bool m_dragging { false };
    BPoint m_press_point;
    u64 m_press_tab { 0 };
    bool m_press_on_close { false };
};

}

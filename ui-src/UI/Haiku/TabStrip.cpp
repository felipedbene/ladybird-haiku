/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <UI/Haiku/Messages.h>
#include <UI/Haiku/TabStrip.h>

#include <AppDefs.h>
#include <Message.h>
#include <String.h>
#include <Window.h>

#include <math.h>

namespace Ladybird {

static constexpr float maximum_tab_width = 220;
static constexpr float minimum_tab_width = 70;
static constexpr float pinned_tab_width = 44;
static constexpr float close_box_size = 12;
static constexpr float group_bar_height = 3;
static constexpr float drag_threshold = 6;
static constexpr float favicon_size = 16;
static constexpr float audio_glyph_size = 14;
static constexpr float new_tab_button_size = 30;
static constexpr bigtime_t throbber_interval = 90000; // 90 ms per spinner step

// A small palette for new groups, cycled by group id.
static rgb_color group_palette(i32 index)
{
    static rgb_color const colors[] = {
        { 66, 133, 244, 255 },  // blue
        { 219, 68, 55, 255 },   // red
        { 198, 145, 0, 255 },   // amber
        { 15, 157, 88, 255 },   // green
        { 171, 71, 188, 255 },  // purple
        { 230, 100, 55, 255 },  // orange
    };
    auto count = static_cast<i32>(sizeof(colors) / sizeof(colors[0]));
    return colors[((index % count) + count) % count];
}

TabStrip::TabStrip()
    : BView("tab strip", B_WILL_DRAW | B_FULL_UPDATE_ON_RESIZE | B_FRAME_EVENTS)
{
    // Draw() paints every pixel of the strip, so app_server must not erase an invalidated area to a view colour
    // first: that erase reaches the screen before Draw() repaints it, and while a tab loads the throbber's
    // repaint would otherwise flash the strip blank about eleven times a second.
    SetViewColor(B_TRANSPARENT_COLOR);
}

TabStrip::~TabStrip()
{
    delete m_throbber;
    for (auto& item : m_items)
        delete item.favicon;
}

void TabStrip::AttachedToWindow()
{
    BView::AttachedToWindow();
    update_throbber();
}

void TabStrip::MessageReceived(BMessage* message)
{
    if (message->what == kMsgTabStripThrob) {
        ++m_throb_phase;
        // Only the throbbers change on a pulse: repaint their 16px boxes, not the whole strip.
        for (auto const& slot : build_slots()) {
            if (slot.is_group_pill)
                continue;
            auto const& item = m_items[slot.item_index];
            if (item.loading)
                Invalidate(favicon_box_for(slot.frame, item.pinned));
        }
        return;
    }
    BView::MessageReceived(message);
}

float TabStrip::strip_height() const
{
    font_height metrics;
    GetFontHeight(&metrics);
    return ceilf(metrics.ascent + metrics.descent + metrics.leading) + 12;
}

BSize TabStrip::MinSize() { return BSize(50, strip_height()); }
BSize TabStrip::MaxSize() { return BSize(B_SIZE_UNLIMITED, strip_height()); }
BSize TabStrip::PreferredSize() { return BSize(400, strip_height()); }

float TabStrip::new_tab_button_width() const
{
    return new_tab_button_size;
}

Optional<size_t> TabStrip::item_index_of(u64 tab_id) const
{
    for (size_t i = 0; i < m_items.size(); ++i) {
        if (m_items[i].tab_id == tab_id)
            return i;
    }
    return {};
}

TabStrip::Group* TabStrip::group(i32 group_id)
{
    for (auto& g : m_groups) {
        if (g.id == group_id)
            return &g;
    }
    return nullptr;
}

TabStrip::Group const* TabStrip::group(i32 group_id) const
{
    for (auto const& g : m_groups) {
        if (g.id == group_id)
            return &g;
    }
    return nullptr;
}

float TabStrip::tab_width_for(size_t normal_count, float reserved) const
{
    if (normal_count == 0)
        return maximum_tab_width;
    auto available = Bounds().Width() - reserved;
    if (available < minimum_tab_width)
        available = minimum_tab_width * static_cast<float>(normal_count);
    auto width = available / static_cast<float>(normal_count);
    if (width > maximum_tab_width)
        width = maximum_tab_width;
    if (width < minimum_tab_width)
        width = minimum_tab_width;
    return width;
}

// The display order: pinned run first, then one slot per expanded tab, and one pill per collapsed group placed at
// its first member's position. Hidden (collapsed) members contribute no slot. The trailing '+' button's width is
// reserved so the last tab never runs under it.
Vector<TabStrip::Slot> TabStrip::build_slots() const
{
    struct Pre {
        bool pill { false };
        size_t item_index { 0 };
        i32 group_id { -1 };
        float width { 0 };
    };
    Vector<Pre> pre;
    Vector<i32> emitted_groups;
    float reserved = new_tab_button_width();
    size_t normal_count = 0;

    for (size_t i = 0; i < m_items.size(); ++i) {
        auto const& item = m_items[i];
        auto const* g = item.group_id >= 0 ? group(item.group_id) : nullptr;
        if (g && g->collapsed) {
            if (emitted_groups.contains_slow(g->id))
                continue;
            emitted_groups.append(g->id);
            BString label { g->name.characters() };
            float w = StringWidth(label.String()) + 24 + group_bar_height;
            pre.append({ true, i, g->id, w });
            reserved += w;
            continue;
        }
        if (item.pinned) {
            pre.append({ false, i, item.group_id, pinned_tab_width });
            reserved += pinned_tab_width;
        } else {
            pre.append({ false, i, item.group_id, 0 });
            ++normal_count;
        }
    }

    float normal_width = tab_width_for(normal_count, reserved);
    Vector<Slot> slots;
    float x = 0;
    for (auto const& p : pre) {
        float w = p.width;
        if (!p.pill && !m_items[p.item_index].pinned)
            w = normal_width;
        BRect frame(floorf(x), 0, floorf(x + w) - 1, Bounds().bottom);
        slots.append({ p.pill, p.item_index, p.group_id, frame });
        x += w;
    }
    return slots;
}

// A pinned tab is compact: its favicon is centred. A normal tab keeps the favicon at the left of the label.
BRect TabStrip::favicon_box_for(BRect tab_frame, bool pinned) const
{
    auto top = floorf((tab_frame.Height() - favicon_size) / 2);
    auto left = pinned ? floorf(tab_frame.left + (tab_frame.Width() - favicon_size) / 2) - 3 : tab_frame.left + 7;
    return BRect(left, top, left + favicon_size, top + favicon_size);
}

BRect TabStrip::close_box_for(BRect tab_frame, bool) const
{
    auto top = floorf((tab_frame.Height() - close_box_size) / 2);
    return BRect(tab_frame.right - close_box_size - 6, top, tab_frame.right - 6, top + close_box_size);
}

// The speaker glyph, when shown, sits just left of the close box.
BRect TabStrip::audio_box_for(BRect tab_frame) const
{
    auto top = floorf((tab_frame.Height() - audio_glyph_size) / 2);
    auto right = tab_frame.right - close_box_size - 6 - 8;
    return BRect(right - audio_glyph_size, top, right, top + audio_glyph_size);
}

// The new-tab button sits at the end of the strip, just past the last slot, so '+' lives in the tab strip rather
// than the toolbar (issue #6, finding 4).
BRect TabStrip::new_tab_button_frame(Vector<Slot> const& slots) const
{
    auto left = slots.is_empty() ? 0.0f : slots.last().frame.right + 1;
    auto right = min(left + new_tab_button_width(), Bounds().right);
    return BRect(left, 0, right, Bounds().bottom);
}

void TabStrip::enforce_pinned_invariant()
{
    Vector<Item> pinned;
    Vector<Item> rest;
    for (auto& item : m_items) {
        if (item.pinned)
            pinned.append(move(item));
        else
            rest.append(move(item));
    }
    m_items.clear();
    for (auto& item : pinned)
        m_items.append(move(item));
    for (auto& item : rest)
        m_items.append(move(item));
}

void TabStrip::add_tab(u64 tab_id)
{
    Item item;
    item.tab_id = tab_id;
    item.label = "New Tab";
    m_items.append(move(item));
    Invalidate();
}

void TabStrip::remove_tab(u64 tab_id)
{
    m_items.remove_all_matching([tab_id](auto const& item) {
        if (item.tab_id != tab_id)
            return false;
        delete item.favicon;
        return true;
    });
    if (m_selected == tab_id)
        m_selected = {};
    // Drop groups that have no members left.
    m_groups.remove_all_matching([this](Group const& g) {
        for (auto const& item : m_items) {
            if (item.group_id == g.id)
                return false;
        }
        return true;
    });
    update_throbber();
    Invalidate();
}

void TabStrip::set_label(u64 tab_id, ByteString label)
{
    for (auto& item : m_items) {
        if (item.tab_id == tab_id) {
            item.label = label.is_empty() ? ByteString { "Untitled" } : move(label);
            Invalidate();
            return;
        }
    }
}

void TabStrip::select(u64 tab_id)
{
    m_selected = tab_id;
    Invalidate();
}

void TabStrip::set_favicon(u64 tab_id, BBitmap* favicon)
{
    for (auto& item : m_items) {
        if (item.tab_id != tab_id)
            continue;
        if (item.favicon != favicon) {
            delete item.favicon;
            item.favicon = favicon;
        }
        Invalidate();
        return;
    }
    // No such tab (it closed before the favicon arrived): do not leak the bitmap.
    delete favicon;
}

void TabStrip::set_loading(u64 tab_id, bool loading)
{
    for (auto& item : m_items) {
        if (item.tab_id == tab_id) {
            item.loading = loading;
            break;
        }
    }
    update_throbber();
    Invalidate();
}

void TabStrip::set_audio(u64 tab_id, bool playing, bool muted)
{
    for (auto& item : m_items) {
        if (item.tab_id == tab_id) {
            item.audio_playing = playing;
            item.audio_muted = muted;
            Invalidate();
            return;
        }
    }
}

void TabStrip::set_theme_color(Optional<rgb_color> const& color)
{
    m_has_theme_color = color.has_value();
    if (color.has_value())
        m_theme_color = color.value();
    Invalidate();
}

Vector<u64> TabStrip::tab_order() const
{
    Vector<u64> order;
    for (auto const& item : m_items)
        order.append(item.tab_id);
    return order;
}

bool TabStrip::is_pinned(u64 tab_id) const
{
    auto idx = item_index_of(tab_id);
    return idx.has_value() && m_items[*idx].pinned;
}

void TabStrip::toggle_pinned(u64 tab_id)
{
    auto idx = item_index_of(tab_id);
    if (!idx.has_value())
        return;
    m_items[*idx].pinned = !m_items[*idx].pinned;
    if (m_items[*idx].pinned)
        m_items[*idx].group_id = -1; // a pinned tab leaves its group (kept simple)
    enforce_pinned_invariant();
    Invalidate();
}

void TabStrip::move_tab(u64 tab_id, size_t to_index)
{
    auto from = item_index_of(tab_id);
    if (!from.has_value())
        return;
    if (to_index >= m_items.size())
        to_index = m_items.size() - 1;
    if (*from == to_index)
        return;
    auto item = m_items.take(*from);
    m_items.insert(to_index, move(item));
    enforce_pinned_invariant();
    Invalidate();
}

i32 TabStrip::new_group_from_tab(u64 tab_id)
{
    auto idx = item_index_of(tab_id);
    if (!idx.has_value() || m_items[*idx].pinned)
        return -1;
    Group g;
    g.id = m_next_group_id++;
    g.name = ByteString::formatted("Group {}", g.id);
    g.color = group_palette(g.id - 1);
    g.collapsed = false;
    m_groups.append(g);
    m_items[*idx].group_id = g.id;
    Invalidate();
    return g.id;
}

void TabStrip::add_tab_to_group(u64 tab_id, i32 group_id)
{
    auto idx = item_index_of(tab_id);
    if (!idx.has_value() || m_items[*idx].pinned || !group(group_id))
        return;
    m_items[*idx].group_id = group_id;
    Invalidate();
}

void TabStrip::remove_tab_from_group(u64 tab_id)
{
    auto idx = item_index_of(tab_id);
    if (!idx.has_value())
        return;
    m_items[*idx].group_id = -1;
    m_groups.remove_all_matching([this](Group const& g) {
        for (auto const& item : m_items) {
            if (item.group_id == g.id)
                return false;
        }
        return true;
    });
    Invalidate();
}

void TabStrip::set_group_name(i32 group_id, ByteString name)
{
    if (auto* g = group(group_id)) {
        g->name = name.is_empty() ? ByteString { "Group" } : move(name);
        Invalidate();
    }
}

void TabStrip::toggle_group_collapsed(i32 group_id)
{
    if (auto* g = group(group_id)) {
        g->collapsed = !g->collapsed;
        Invalidate();
    }
}

i32 TabStrip::group_of(u64 tab_id) const
{
    auto idx = item_index_of(tab_id);
    return idx.has_value() ? m_items[*idx].group_id : -1;
}

ByteString TabStrip::group_name(i32 group_id) const
{
    if (auto const* g = group(group_id))
        return g->name;
    return {};
}

Vector<i32> TabStrip::group_ids() const
{
    Vector<i32> ids;
    for (auto const& g : m_groups)
        ids.append(g.id);
    return ids;
}

// One repeating pulse drives every loading tab's spinner; it runs only while at least one tab is
// loading, so an idle strip costs nothing.
void TabStrip::update_throbber()
{
    bool any_loading = false;
    for (auto const& item : m_items) {
        if (item.loading) {
            any_loading = true;
            break;
        }
    }
    if (any_loading && m_throbber == nullptr && Window() != nullptr) {
        BMessage pulse(kMsgTabStripThrob);
        m_throbber = new BMessageRunner(BMessenger(this), &pulse, throbber_interval);
    } else if (!any_loading && m_throbber != nullptr) {
        delete m_throbber;
        m_throbber = nullptr;
        m_throb_phase = 0;
    }
}

// The favicon slot: a spinning throbber while the tab loads, otherwise the page's favicon, otherwise a
// neutral placeholder so the label column always starts at a stable x.
void TabStrip::draw_favicon_area(BRect icon_box, Item const& item)
{
    if (item.loading) {
        auto base = ui_color(B_PANEL_BACKGROUND_COLOR);
        auto cx = icon_box.left + icon_box.Width() / 2;
        auto cy = icon_box.top + icon_box.Height() / 2;
        float radius = favicon_size / 2 - 1;
        int lead = m_throb_phase % 8;
        PushState();
        SetPenSize(2);
        for (int s = 0; s < 8; ++s) {
            float angle = static_cast<float>(s) * static_cast<float>(M_PI) / 4.0f;
            int age = ((lead - s) + 8) % 8;                 // 0 = lead (darkest/brightest spoke)
            float tint = 1.9f - static_cast<float>(age) * 0.12f;
            if (tint < 1.05f)
                tint = 1.05f;
            SetHighColor(tint_color(base, tint));
            BPoint inner(cx + cosf(angle) * radius * 0.4f, cy + sinf(angle) * radius * 0.4f);
            BPoint outer(cx + cosf(angle) * radius, cy + sinf(angle) * radius);
            StrokeLine(inner, outer);
        }
        PopState();
        return;
    }
    if (item.favicon != nullptr) {
        PushState();
        SetDrawingMode(B_OP_ALPHA);
        SetBlendingMode(B_PIXEL_ALPHA, B_ALPHA_OVERLAY);
        DrawBitmap(item.favicon, item.favicon->Bounds(), icon_box);
        PopState();
        return;
    }
    auto base = ui_color(B_PANEL_BACKGROUND_COLOR);
    SetHighColor(tint_color(base, B_DARKEN_2_TINT));
    StrokeRect(icon_box.InsetByCopy(2, 2));
}

// A small speaker drawn from primitives (no font dependency): a cone, plus sound waves when audible or a
// diagonal slash when muted.
void TabStrip::draw_audio_glyph(BRect box, bool muted)
{
    auto base = ui_color(B_PANEL_BACKGROUND_COLOR);
    PushState();
    SetHighColor(tint_color(base, B_DARKEN_4_TINT));
    float h = box.Height();
    float bx = box.left;
    float by = box.top;
    // A speaker built from a body rect and a taller cone-mouth rect, with straight sound waves (or a
    // diagonal slash when muted). Composed only of rects and lines so it renders identically on screen
    // and in replayed remote-desktop captures, which do not paint polygons or arcs.
    BRect body(bx, by + h * 0.34f, bx + h * 0.30f, by + h * 0.66f);
    FillRect(body);
    BRect mouth(body.right, by + h * 0.18f, body.right + h * 0.20f, by + h * 0.82f);
    FillRect(mouth);
    if (muted) {
        SetPenSize(2);
        StrokeLine(BPoint(box.left, box.top), BPoint(box.right, box.bottom));
    } else {
        SetPenSize(1);
        float wx = mouth.right + 3;
        StrokeLine(BPoint(wx, by + h * 0.34f), BPoint(wx, by + h * 0.66f));
        StrokeLine(BPoint(wx + 3, by + h * 0.26f), BPoint(wx + 3, by + h * 0.74f));
    }
    PopState();
}

void TabStrip::FrameResized(float width, float height)
{
    BView::FrameResized(width, height);
    Invalidate();
}

void TabStrip::Draw(BRect)
{
    auto readable = [](rgb_color bg) -> rgb_color {
        // Rec. 601 luma picks black or white text so a tinted strip stays legible.
        auto luma = 0.299f * bg.red + 0.587f * bg.green + 0.114f * bg.blue;
        return luma > 140 ? rgb_color { 0, 0, 0, 255 } : rgb_color { 255, 255, 255, 255 };
    };
    auto base = m_has_theme_color ? m_theme_color : ui_color(B_PANEL_BACKGROUND_COLOR);
    SetHighColor(base);
    FillRect(Bounds());

    font_height metrics;
    GetFontHeight(&metrics);
    float baseline = floorf((Bounds().Height() + metrics.ascent - metrics.descent) / 2);

    auto slots = build_slots();
    for (auto const& slot : slots) {
        if (slot.is_group_pill) {
            auto const* g = group(slot.group_id);
            auto frame = slot.frame.InsetByCopy(2, 3);
            rgb_color color = g ? g->color : base;
            SetHighColor(color);
            FillRect(frame);
            BString label { g ? g->name.characters() : "Group" };
            TruncateString(&label, B_TRUNCATE_END, frame.Width() - 10);
            SetHighColor(make_color(255, 255, 255, 255));
            SetLowColor(color);
            DrawString(label.String(), BPoint(frame.left + 6, baseline));
            continue;
        }

        auto const& item = m_items[slot.item_index];
        auto frame = slot.frame;
        auto selected = m_selected == item.tab_id;

        auto body = frame.InsetByCopy(1, 2);
        SetHighColor(selected ? ui_color(B_DOCUMENT_BACKGROUND_COLOR) : tint_color(base, B_DARKEN_1_TINT));
        FillRect(body);
        SetHighColor(tint_color(base, B_DARKEN_3_TINT));
        StrokeRect(body);

        // Group colour bar along the top edge of an expanded grouped tab.
        if (item.group_id >= 0) {
            if (auto const* g = group(item.group_id)) {
                SetHighColor(g->color);
                FillRect(BRect(frame.left + 2, frame.top + 2, frame.right - 2, frame.top + 2 + group_bar_height));
            }
        }

        // Active-tab cue (issue #6, finding 3): the selected tab keeps the document background and carries a
        // solid accent bar along its top edge, so the active tab is unmistakable. It always names the page shown
        // below, because select() is driven only by WindowModel::activate_tab (the same signal that swaps the card).
        // Drawn after the group bar so the active cue wins on a grouped tab.
        if (selected) {
            SetHighColor(ui_color(B_CONTROL_HIGHLIGHT_COLOR));
            FillRect(BRect(body.left, body.top, body.right, body.top + 2));
        }

        auto icon_box = favicon_box_for(frame, item.pinned);
        draw_favicon_area(icon_box, item);

        if (item.pinned) {
            // A pin mark so a pinned (compact) tab reads as pinned without a close box. A small square rather than
            // an ellipse, so it also shows in remote-desktop captures, which do not paint arcs.
            SetHighColor(tint_color(base, B_DARKEN_4_TINT));
            float cy = floorf(frame.Height() / 2);
            FillRect(BRect(frame.right - 9, cy - 2, frame.right - 6, cy + 1));
            continue;
        }

        auto close_box = close_box_for(frame, false);
        bool show_audio = item.audio_playing || item.audio_muted;
        float text_right = close_box.left - 6;
        if (show_audio) {
            auto audio_box = audio_box_for(frame);
            draw_audio_glyph(audio_box, item.audio_muted);
            text_right = audio_box.left - 4;
        }

        float text_left = icon_box.right + 6;
        BString label { item.label.characters() };
        TruncateString(&label, B_TRUNCATE_END, max(10.0f, text_right - text_left));
        auto unselected_text = m_has_theme_color ? readable(tint_color(base, B_DARKEN_1_TINT)) : ui_color(B_PANEL_TEXT_COLOR);
        SetHighColor(selected ? ui_color(B_DOCUMENT_TEXT_COLOR) : unselected_text);
        SetLowColor(selected ? ui_color(B_DOCUMENT_BACKGROUND_COLOR) : tint_color(base, B_DARKEN_1_TINT));
        DrawString(label.String(), BPoint(text_left, baseline));

        // The close glyph: a drawn cross, so it does not depend on a font having U+00D7.
        SetHighColor(tint_color(base, B_DARKEN_4_TINT));
        auto cross = close_box.InsetByCopy(2, 2);
        StrokeLine(cross.LeftTop(), cross.RightBottom());
        StrokeLine(cross.LeftBottom(), cross.RightTop());
    }

    // The new-tab button at the end of the strip (issue #6, finding 4): a bordered box with a drawn '+'.
    auto button = new_tab_button_frame(slots);
    auto button_body = button.InsetByCopy(2, 3);
    SetHighColor(tint_color(base, B_LIGHTEN_1_TINT));
    FillRect(button_body);
    SetHighColor(tint_color(base, B_DARKEN_2_TINT));
    StrokeRect(button_body);
    SetHighColor(ui_color(B_PANEL_TEXT_COLOR));
    SetPenSize(2);
    auto cx = floorf(button_body.left + button_body.Width() / 2);
    auto cy = floorf(button_body.top + button_body.Height() / 2);
    StrokeLine(BPoint(cx - 4, cy), BPoint(cx + 4, cy));
    StrokeLine(BPoint(cx, cy - 4), BPoint(cx, cy + 4));
    SetPenSize(1);
}

void TabStrip::MouseDown(BPoint where)
{
    if (!Window())
        return;
    int32 buttons = 0;
    if (auto* current = Window()->CurrentMessage())
        current->FindInt32("buttons", &buttons);

    auto slots = build_slots();

    // New-tab button at the end of the strip (issue #6, finding 4).
    if (new_tab_button_frame(slots).Contains(where)) {
        if (!(buttons & B_SECONDARY_MOUSE_BUTTON))
            Window()->PostMessage(kMsgNewTab);
        return;
    }

    for (auto const& slot : slots) {
        if (!slot.frame.Contains(where))
            continue;

        if (slot.is_group_pill) {
            // A collapsed group's pill: primary click expands it; right click offers the group menu via its first tab.
            if (buttons & B_SECONDARY_MOUSE_BUTTON) {
                for (auto const& item : m_items) {
                    if (item.group_id == slot.group_id) {
                        BMessage message(kMsgShowTabMenu);
                        message.AddUInt64("tab", item.tab_id);
                        auto screen = ConvertToScreen(where);
                        message.AddInt32("x", static_cast<int32>(screen.x));
                        message.AddInt32("y", static_cast<int32>(screen.y));
                        Window()->PostMessage(&message);
                        break;
                    }
                }
                return;
            }
            toggle_group_collapsed(slot.group_id);
            return;
        }

        auto const& item = m_items[slot.item_index];
        if (buttons & B_SECONDARY_MOUSE_BUTTON) {
            BMessage message(kMsgShowTabMenu);
            message.AddUInt64("tab", item.tab_id);
            auto screen = ConvertToScreen(where);
            message.AddInt32("x", static_cast<int32>(screen.x));
            message.AddInt32("y", static_cast<int32>(screen.y));
            Window()->PostMessage(&message);
            return;
        }

        // The speaker glyph toggles that tab's mute state (issue #7).
        if (!item.pinned && (item.audio_playing || item.audio_muted) && audio_box_for(slot.frame).Contains(where)) {
            BMessage mute(kMsgToggleTabMute);
            mute.AddUInt64("tab", item.tab_id);
            Window()->PostMessage(&mute);
            return;
        }

        m_press_active = true;
        m_dragging = false;
        m_press_point = where;
        m_press_tab = item.tab_id;
        m_press_on_close = !item.pinned && close_box_for(slot.frame, false).Contains(where);
        SetMouseEventMask(B_POINTER_EVENTS, B_LOCK_WINDOW_FOCUS);
        return;
    }
}

void TabStrip::MouseMoved(BPoint where, uint32, BMessage const*)
{
    if (!m_press_active || m_press_on_close)
        return;
    if (!m_dragging && fabsf(where.x - m_press_point.x) < drag_threshold)
        return;
    m_dragging = true;

    auto press_idx = item_index_of(m_press_tab);
    if (!press_idx.has_value())
        return;
    bool pinned = m_items[*press_idx].pinned;

    auto slots = build_slots();
    for (auto const& slot : slots) {
        if (slot.is_group_pill)
            continue;
        if (where.x < slot.frame.left || where.x > slot.frame.right)
            continue;
        if (m_items[slot.item_index].pinned != pinned)
            continue;
        move_tab(m_press_tab, slot.item_index);
        return;
    }
}

void TabStrip::MouseUp(BPoint)
{
    if (!m_press_active)
        return;
    bool was_dragging = m_dragging;
    bool on_close = m_press_on_close;
    u64 tab = m_press_tab;
    m_press_active = false;
    m_dragging = false;
    m_press_on_close = false;
    if (was_dragging || !Window())
        return;
    BMessage message(on_close ? kMsgCloseTab : kMsgSelectTab);
    message.AddUInt64("tab", tab);
    Window()->PostMessage(&message);
}

}

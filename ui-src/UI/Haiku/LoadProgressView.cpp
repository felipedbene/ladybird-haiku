/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <UI/Haiku/LoadProgressView.h>
#include <UI/Haiku/Messages.h>

#include <MessageRunner.h>
#include <Messenger.h>
#include <Window.h>

namespace Ladybird {

static constexpr float kBarHeight = 3;
static constexpr bigtime_t kTickInterval = 40000; // 40 ms
static constexpr float kPhaseStep = 0.03f;

LoadProgressView::LoadProgressView()
    : BView("load progress", B_WILL_DRAW | B_FRAME_EVENTS)
{
}

LoadProgressView::~LoadProgressView()
{
    delete m_runner;
}

void LoadProgressView::AttachedToWindow()
{
    // Draw() paints every pixel exactly once, so app_server must not erase to a view colour first; that erase
    // is a visible blink on every 40 ms tick.
    SetViewColor(B_TRANSPARENT_COLOR);
    if (m_loading)
        start_animation();
}

void LoadProgressView::DetachedFromWindow()
{
    stop_animation();
}

void LoadProgressView::set_loading(bool loading)
{
    if (m_loading == loading)
        return;
    m_loading = loading;
    if (m_loading) {
        m_phase = 0;
        start_animation();
    } else {
        stop_animation();
    }
    Invalidate();
}

void LoadProgressView::start_animation()
{
    if (m_runner != nullptr || Window() == nullptr)
        return;
    m_runner = new BMessageRunner(BMessenger(this), new BMessage(kMsgProgressTick), kTickInterval);
}

void LoadProgressView::stop_animation()
{
    delete m_runner;
    m_runner = nullptr;
}

void LoadProgressView::MessageReceived(BMessage* message)
{
    if (message->what == kMsgProgressTick) {
        // Repaint only where the segment was and where it is now.
        BRect before = segment_rect();
        m_phase += kPhaseStep;
        if (m_phase > 1.0f)
            m_phase -= 1.0f;
        BRect after = segment_rect();
        if (before.IsValid() && after.IsValid())
            Invalidate(before | after);
        else
            Invalidate();
        return;
    }
    BView::MessageReceived(message);
}

// The highlighted segment (~35% of the width) at the current phase, clipped to the bounds. Invalid when it is
// entirely outside them (the start and end of a sweep).
BRect LoadProgressView::segment_rect() const
{
    BRect bounds = Bounds();
    float width = bounds.Width();
    float segment = width * 0.35f;
    float start = m_phase * (width + segment) - segment;
    BRect fill(bounds.left + start, bounds.top, bounds.left + start + segment, bounds.bottom);
    if (fill.left < bounds.left)
        fill.left = bounds.left;
    if (fill.right > bounds.right)
        fill.right = bounds.right;
    if (fill.right <= fill.left)
        return BRect();
    return fill;
}

void LoadProgressView::Draw(BRect)
{
    BRect bounds = Bounds();
    // Idle: blend into the chrome so the line disappears.
    if (!m_loading) {
        SetHighColor(ui_color(B_PANEL_BACKGROUND_COLOR));
        FillRect(bounds);
        return;
    }

    // Each pixel is painted once (track left of the segment, the segment, track right of it), so no area is
    // filled with the track colour and then repainted -- over a remote desktop that overdraw is a flicker.
    rgb_color track = tint_color(ui_color(B_PANEL_BACKGROUND_COLOR), B_DARKEN_1_TINT);
    BRect fill = segment_rect();
    if (!fill.IsValid()) {
        SetHighColor(track);
        FillRect(bounds);
        return;
    }
    SetHighColor(track);
    if (fill.left > bounds.left)
        FillRect(BRect(bounds.left, bounds.top, fill.left - 1, bounds.bottom));
    if (fill.right < bounds.right)
        FillRect(BRect(fill.right + 1, bounds.top, bounds.right, bounds.bottom));
    SetHighColor(ui_color(B_CONTROL_HIGHLIGHT_COLOR));
    FillRect(fill);
}

BSize LoadProgressView::MinSize()
{
    return BSize(0, kBarHeight);
}

BSize LoadProgressView::MaxSize()
{
    return BSize(B_SIZE_UNLIMITED, kBarHeight);
}

BSize LoadProgressView::PreferredSize()
{
    return BSize(B_SIZE_UNLIMITED, kBarHeight);
}

}

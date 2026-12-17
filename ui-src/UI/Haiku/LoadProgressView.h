/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

#include <Size.h>
#include <View.h>

class BMessageRunner;

namespace Ladybird {

// A thin load-progress line under the toolbar (issue #7). LibWebView reports loading as a boolean
// (ViewImplementation::is_loading(); on_load_start / on_load_finish) and exposes no byte-level progress,
// so this is an indeterminate animation: a highlighted segment sweeps across while a page loads and the
// line clears when loading ends. Driven by a BMessageRunner tick on the window thread.
class LoadProgressView final : public BView {
public:
    LoadProgressView();
    virtual ~LoadProgressView() override;

    void set_loading(bool);

    virtual void AttachedToWindow() override;
    virtual void DetachedFromWindow() override;
    virtual void Draw(BRect update_rect) override;
    virtual void MessageReceived(BMessage*) override;
    virtual BSize MinSize() override;
    virtual BSize MaxSize() override;
    virtual BSize PreferredSize() override;

private:
    void start_animation();
    void stop_animation();
    BRect segment_rect() const;

    bool m_loading { false };
    float m_phase { 0 }; // 0..1 sweep position
    BMessageRunner* m_runner { nullptr };
};

}

/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

#include <AK/Atomic.h>
#include <AK/AtomicRefCounted.h>
#include <LibGfx/Rect.h>
#include <LibGfx/Size.h>

#include <Autolock.h>
#include <Bitmap.h>
#include <Cursor.h>
#include <Locker.h>
#include <Messenger.h>

namespace Ladybird {

// The only state shared between a tab's Core-side WebViewBridge [C] and its window-side PageView [W].
// Everything below `lock` is guarded by it. `lock` is a leaf: nobody takes another lock, sends a message
// or waits for another thread while holding it -- except PageView::Draw, which holds it across DrawBitmap
// (a synchronous app_server call that never depends on our threads), so that [C] cannot overwrite pixels
// app_server is still reading (src/kits/interface/View.cpp:3126-3143).
struct PresentSurface final : public AtomicRefCounted<PresentSurface> {
    AK_ALLOC_WITH_KMALLOC;

    ~PresentSurface()
    {
        delete bitmap;
        delete pending_cursor;
    }

    BLocker lock { "ladybird present" };

    // Written by [C] (WebViewBridge::present_front_bitmap), read by [W] (PageView::Draw).
    BBitmap* bitmap { nullptr };
    Gfx::IntSize size;
    Gfx::IntRect damage;                        // accumulated until [W] invalidates it
    rgb_color background { 255, 255, 255, 255 };
    BCursor* pending_cursor { nullptr };        // handed from [C] to [W]

    // Written by [W] in AttachedToWindow/DetachedFromWindow, copied by [C] before sending.
    BMessenger page_view;

    // At most one kMsgFrameReady in flight per view; damage accumulates meanwhile.
    Atomic<bool> frame_message_pending { false };

    BMessenger messenger()
    {
        BAutolock locker(lock);
        return page_view;
    }
};

}

/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <UI/Haiku/ExtensionMessages.h>
#include <UI/Haiku/ExtensionToolbar.h>

#include <Bitmap.h>
#include <Button.h>
#include <GroupLayout.h>
#include <GroupLayoutBuilder.h>
#include <LayoutBuilder.h>
#include <Message.h>
#include <Window.h>

namespace Ladybird {

ExtensionToolbar::ExtensionToolbar()
    : BView("extensions_toolbar", B_WILL_DRAW | B_SUPPORTS_LAYOUT)
{
    auto* layout = new BGroupLayout(B_HORIZONTAL, 2.0f);
    SetLayout(layout);
    layout->SetInsets(0, 0, 0, 0);
    // Nothing is loaded at first, so the strip starts hidden and shows itself once a button arrives.
    Hide();
}

ExtensionToolbar::~ExtensionToolbar() = default;

void ExtensionToolbar::AttachedToWindow()
{
    BView::AttachedToWindow();
    AdoptSystemColors();
}

void ExtensionToolbar::clear_buttons()
{
    while (auto* child = ChildAt(0)) {
        RemoveChild(child);
        delete child;
    }
}

// Each entry's icon arrives as width*height RGBA bytes; BBitmap's B_RGBA32 wants BGRA on a little-endian host, so
// swap the red and blue channels into a fresh BBitmap the button owns a copy of.
static BBitmap* bitmap_from_rgba(void const* rgba, int32 width, int32 height)
{
    if (!rgba || width <= 0 || height <= 0)
        return nullptr;
    auto* bitmap = new BBitmap(BRect(0, 0, width - 1, height - 1), B_RGBA32);
    if (bitmap->InitCheck() != B_OK) {
        delete bitmap;
        return nullptr;
    }
    auto const* src = static_cast<uint8 const*>(rgba);
    auto* dst = static_cast<uint8*>(bitmap->Bits());
    int32 const row = bitmap->BytesPerRow();
    for (int32 y = 0; y < height; ++y) {
        for (int32 x = 0; x < width; ++x) {
            int32 const si = (y * width + x) * 4;
            uint8* d = dst + y * row + x * 4;
            d[0] = src[si + 2]; // B
            d[1] = src[si + 1]; // G
            d[2] = src[si + 0]; // R
            d[3] = src[si + 3]; // A
        }
    }
    return bitmap;
}

void ExtensionToolbar::apply_list(BMessage const& list)
{
    clear_buttons();

    int32 count = 0;
    BString id;
    for (int32 i = 0; list.FindString("id", i, &id) == B_OK; ++i) {
        BString name;
        if (list.FindString("name", i, &name) != B_OK)
            name = id;

        auto* message = new BMessage(kMsgExtButtonClicked);
        message->AddString("id", id.String());

        // A short, font-only label is the fallback when the extension set no action icon.
        BString short_label = name;
        if (short_label.Length() > 2)
            short_label.Truncate(2);
        auto* button = new BButton("ext", short_label.String(), message);
        button->SetToolTip(name.String());
        button->SetExplicitMinSize(BSize(26, 26));
        button->SetExplicitMaxSize(BSize(28, 28));

        int32 iw = 0, ih = 0;
        void const* bits = nullptr;
        ssize_t bits_len = 0;
        if (list.FindInt32("iw", i, &iw) == B_OK && list.FindInt32("ih", i, &ih) == B_OK
            && list.FindData("icon", B_RAW_TYPE, i, &bits, &bits_len) == B_OK
            && bits_len >= static_cast<ssize_t>(iw) * ih * 4) {
            if (auto* bitmap = bitmap_from_rgba(bits, iw, ih)) {
                button->SetIcon(bitmap);
                button->SetLabel("");
                delete bitmap; // SetIcon keeps its own copy
            }
        }

        AddChild(button);
        ++count;
    }

    if (count > 0) {
        if (IsHidden())
            Show();
    } else if (!IsHidden()) {
        Hide();
    }
}

}

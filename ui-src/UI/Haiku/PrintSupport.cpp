/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <UI/Haiku/PrintSupport.h>

#include <Bitmap.h>
#include <PrintJob.h>
#include <Rect.h>
#include <TranslationUtils.h>
#include <View.h>
#include <Window.h>

#include <math.h>

namespace Ladybird {

namespace {

// A window-attached view that draws the whole page image scaled to fill its bounds. BPrintJob::DrawView replays the
// view's Draw() for each paper page's slice, so the view is sized to the full scaled document and the Print Kit
// clips each page to the slice it asks for.
class BitmapPrintView final : public BView {
public:
    BitmapPrintView(BRect frame, BBitmap* bitmap)
        : BView(frame, "ladybird_print_view", B_FOLLOW_NONE, B_WILL_DRAW)
        , m_bitmap(bitmap)
    {
        SetViewColor(255, 255, 255);
    }

    virtual void Draw(BRect update_rect) override
    {
        // Paper is white; a page-image with transparent regions must not print those as black.
        SetHighColor(255, 255, 255);
        FillRect(update_rect);
        if (m_bitmap != nullptr)
            DrawBitmap(m_bitmap, m_bitmap->Bounds(), Bounds());
    }

private:
    BBitmap* m_bitmap { nullptr };
};

}

bool print_image_file(char const* image_path, char const* job_name)
{
    BBitmap* bitmap = BTranslationUtils::GetBitmapFile(image_path);
    if (bitmap == nullptr || !bitmap->IsValid()) {
        delete bitmap;
        return false;
    }

    BPrintJob job(job_name);

    // Native Page Setup, then Print. Either Cancel aborts the whole job.
    if (job.ConfigPage() != B_OK) {
        delete bitmap;
        return false;
    }
    if (job.ConfigJob() != B_OK) {
        delete bitmap;
        return false;
    }

    BRect printable = job.PrintableRect();
    float page_width = printable.Width();
    float page_height = printable.Height();
    if (page_width <= 0.0f || page_height <= 0.0f) {
        delete bitmap;
        return false;
    }

    // Fit the image to the printable width (never upscale), then paginate down its scaled height.
    float image_width = bitmap->Bounds().Width() + 1.0f;
    float image_height = bitmap->Bounds().Height() + 1.0f;
    float scale = page_width / image_width;
    if (scale > 1.0f)
        scale = 1.0f;
    float scaled_width = image_width * scale;
    float scaled_height = image_height * scale;

    int total_pages = static_cast<int>(ceilf(scaled_height / page_height));
    if (total_pages < 1)
        total_pages = 1;

    // ConfigJob's page range is 1-based; LastPage() can be a large sentinel meaning "to the end".
    int first_page = job.FirstPage();
    int last_page = job.LastPage();
    if (first_page < 1)
        first_page = 1;
    if (last_page < first_page || last_page > total_pages)
        last_page = total_pages;

    // Offscreen host looper for the print view; never shown. Lock before AddChild (the looper thread is idle, so
    // this thread owns the window) and keep the lock held for the DrawView calls, which lock the looper recursively
    // on this same thread.
    BRect view_frame(0.0f, 0.0f, scaled_width - 1.0f, scaled_height - 1.0f);
    BWindow* host = new BWindow(BRect(0.0f, 0.0f, scaled_width, scaled_height), "ladybird_print_host",
        B_UNTYPED_WINDOW, B_NOT_RESIZABLE | B_NOT_MOVABLE | B_AVOID_FRONT | B_AVOID_FOCUS, 0);
    BitmapPrintView* view = new BitmapPrintView(view_frame, bitmap);
    host->Lock();
    host->AddChild(view);

    job.BeginJob();
    for (int page = first_page; page <= last_page && job.CanContinue(); ++page) {
        float top = static_cast<float>(page - 1) * page_height;
        float bottom = top + page_height - 1.0f;
        if (bottom > scaled_height - 1.0f)
            bottom = scaled_height - 1.0f;
        BRect slice(0.0f, top, scaled_width - 1.0f, bottom);
        job.DrawView(view, slice, printable.LeftTop());
        job.SpoolPage();
    }
    job.CommitJob();

    host->Quit(); // deletes the window and its child view
    delete bitmap;
    return true;
}

}

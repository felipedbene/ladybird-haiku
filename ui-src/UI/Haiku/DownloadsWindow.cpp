/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <LibWebView/Application.h>
#include <UI/Haiku/Application.h>
#include <UI/Haiku/DownloadManager.h>
#include <UI/Haiku/DownloadsWindow.h>

#include <AK/NumberFormat.h>

#include <Button.h>
#include <Entry.h>
#include <LayoutBuilder.h>
#include <ListView.h>
#include <Message.h>
#include <Path.h>
#include <Roster.h>
#include <ScrollView.h>
#include <StringView.h>

namespace Ladybird {

// DownloadStatus (LibWebView/FileDownloader.h): the order is fixed, so these indices mirror it.
enum : int32 {
    StatusInProgress = 0,
    StatusPaused = 1,
    StatusCompleted = 2,
    StatusCanceled = 3,
    StatusFailed = 4,
};

static BString human_size(uint64 bytes)
{
    // AK::human_readable_size returns a String like "20.0 MiB"; reuse it so the window agrees with the rest of
    // the engine's size formatting.
    return BString { AK::human_readable_size(bytes).to_byte_string().characters() };
}

DownloadRow::DownloadRow(BMessage const& message)
    : BListItem()
{
    update_from(message);
}

void DownloadRow::update_from(BMessage const& message)
{
    m_id = message.GetUInt64("id", m_id);
    m_name = message.GetString("name", m_name.characters());
    m_path = message.GetString("path", m_path.characters());
    m_dir = message.GetString("dir", m_dir.characters());
    m_url = message.GetString("url", m_url.characters());
    m_status = message.GetInt32("status", m_status);
    m_downloaded = message.GetUInt64("downloaded", m_downloaded);
    m_has_total = message.HasUInt64("total");
    m_total = message.GetUInt64("total", m_total);
    m_has_progress = message.HasDouble("progress");
    m_progress = message.GetDouble("progress", m_progress);
    m_has_bps = message.HasUInt64("bps");
    m_bps = message.GetUInt64("bps", m_bps);
    m_can_resume = message.GetBool("can_resume", m_can_resume);
    m_active = message.GetBool("active", m_active);
    m_error = message.GetString("error", "");
}

bool DownloadRow::completed() const
{
    return m_status == StatusCompleted;
}

BString DownloadRow::status_line() const
{
    BString line;
    switch (m_status) {
    case StatusInProgress:
        line << human_size(m_downloaded) << " of " << (m_has_total ? human_size(m_total) : BString { "unknown size" });
        if (m_has_bps)
            line << "  —  " << human_size(m_bps) << "/s";
        break;
    case StatusPaused:
        line << "Paused — " << human_size(m_downloaded);
        if (m_has_total)
            line << " of " << human_size(m_total);
        break;
    case StatusCompleted:
        line << "Completed — " << human_size(m_has_total ? m_total : m_downloaded);
        break;
    case StatusCanceled:
        line << "Canceled";
        break;
    case StatusFailed:
        line << "Failed";
        if (!m_error.is_empty())
            line << ": " << m_error.characters();
        break;
    default:
        break;
    }
    return line;
}

void DownloadRow::Update(BView* owner, BFont const* font)
{
    BListItem::Update(owner, font);
    font_height fh;
    font->GetHeight(&fh);
    m_line_height = fh.ascent + fh.descent + fh.leading;
    // Two text lines, a progress bar, and padding.
    SetHeight(m_line_height * 2 + 18);
}

void DownloadRow::DrawItem(BView* owner, BRect frame, bool)
{
    rgb_color background = IsSelected() ? ui_color(B_LIST_SELECTED_BACKGROUND_COLOR) : ui_color(B_LIST_BACKGROUND_COLOR);
    owner->SetHighColor(background);
    owner->FillRect(frame);

    rgb_color text_color = IsSelected() ? ui_color(B_LIST_SELECTED_ITEM_TEXT_COLOR) : ui_color(B_LIST_ITEM_TEXT_COLOR);
    owner->SetHighColor(text_color);
    owner->SetLowColor(background);

    font_height fh;
    owner->GetFontHeight(&fh);
    float const left = frame.left + 8;
    float baseline = frame.top + fh.ascent + 3;

    owner->DrawString(m_name.is_empty() ? "(unnamed)" : m_name.characters(), BPoint(left, baseline));

    baseline += m_line_height;
    owner->DrawString(status_line().String(), BPoint(left, baseline));

    // A thin progress bar while the transfer is live and its total is known.
    if ((m_status == StatusInProgress || m_status == StatusPaused) && m_has_progress) {
        BRect bar(left, frame.bottom - 9, frame.right - 8, frame.bottom - 4);
        owner->SetHighColor(tint_color(text_color, B_LIGHTEN_2_TINT));
        owner->StrokeRect(bar);
        BRect fill = bar;
        fill.InsetBy(1, 1);
        fill.right = fill.left + fill.Width() * static_cast<float>(m_progress);
        owner->SetHighColor(ui_color(B_CONTROL_HIGHLIGHT_COLOR));
        owner->FillRect(fill);
    }
}

DownloadsWindow::DownloadsWindow()
    : BWindow(BRect(100, 100, 640, 460), "Downloads", B_TITLED_WINDOW,
        B_AUTO_UPDATE_SIZE_LIMITS | B_ASYNCHRONOUS_CONTROLS | B_NOT_ZOOMABLE)
{
    m_empty = new BStringView("empty", "No downloads yet.");
    m_empty->SetAlignment(B_ALIGN_CENTER);

    m_list = new BListView("downloads", B_SINGLE_SELECTION_LIST);
    m_list->SetSelectionMessage(new BMessage(kMsgDownloadSelection));
    m_list->SetInvocationMessage(new BMessage(kMsgDownloadOpen)); // double-click opens
    auto* scroll = new BScrollView("scroll", m_list, 0, false, true, B_FANCY_BORDER);

    m_open_button = new BButton("open", "Open", new BMessage(kMsgDownloadOpen));
    m_show_button = new BButton("show", "Show in Tracker", new BMessage(kMsgDownloadShow));
    m_cancel_button = new BButton("cancel", "Cancel", new BMessage(kMsgDownloadCancel));

    BLayoutBuilder::Group<>(this, B_VERTICAL, B_USE_SMALL_SPACING)
        .SetInsets(B_USE_WINDOW_SPACING)
        .Add(m_empty)
        .Add(scroll, 1.0f)
        .AddGroup(B_HORIZONTAL, B_USE_SMALL_SPACING)
            .Add(m_open_button)
            .Add(m_show_button)
            .AddGlue()
            .Add(m_cancel_button)
        .End();

    m_list->SetTarget(this);
    m_open_button->SetTarget(this);
    m_show_button->SetTarget(this);
    m_cancel_button->SetTarget(this);

    update_empty_label();
    update_buttons();
}

DownloadRow* DownloadsWindow::row_for_id(u64 id) const
{
    for (int32 i = 0; i < m_list->CountItems(); ++i) {
        auto* row = static_cast<DownloadRow*>(m_list->ItemAt(i));
        if (row != nullptr && row->id() == id)
            return row;
    }
    return nullptr;
}

DownloadRow* DownloadsWindow::selected_row() const
{
    return static_cast<DownloadRow*>(m_list->ItemAt(m_list->CurrentSelection()));
}

void DownloadsWindow::update_empty_label()
{
    bool empty = m_list->CountItems() == 0;
    if (empty && m_empty->IsHidden(m_empty))
        m_empty->Show();
    else if (!empty && !m_empty->IsHidden(m_empty))
        m_empty->Hide();
}

void DownloadsWindow::update_buttons()
{
    auto* row = selected_row();
    m_open_button->SetEnabled(row != nullptr && row->completed());
    m_show_button->SetEnabled(row != nullptr);
    m_cancel_button->SetEnabled(row != nullptr && row->is_active());
}

void DownloadsWindow::open_selected()
{
    auto* row = selected_row();
    if (row == nullptr || !row->completed() || row->path().is_empty())
        return;
    BEntry entry(row->path().characters());
    entry_ref ref;
    if (entry.GetRef(&ref) == B_OK)
        be_roster->Launch(&ref);
}

void DownloadsWindow::show_selected_in_tracker()
{
    auto* row = selected_row();
    if (row == nullptr || row->directory().is_empty())
        return;
    // Open the containing folder in Tracker. The file itself may still be a temporary until the transfer finishes,
    // so the reliable, always-valid target is its directory.
    BEntry dir(row->directory().characters());
    entry_ref ref;
    if (dir.GetRef(&ref) == B_OK)
        be_roster->Launch(&ref);
}

void DownloadsWindow::cancel_selected()
{
    auto* row = selected_row();
    if (row == nullptr || !row->is_active())
        return;
    u64 id = row->id();
    // Cancelling is the engine's to do; it lives on the Core thread. The resulting state change comes back as a
    // kMsgDownloadSync (status Canceled) through the observer.
    Application::post_to_core([id] {
        WebView::Application::the().file_downloader().cancel_download(id);
    });
}

void DownloadsWindow::MessageReceived(BMessage* message)
{
    switch (message->what) {
    case kMsgDownloadActivate:
        if (!IsActive())
            Activate(true);
        return;
    case kMsgDownloadClear:
        while (m_list->CountItems() > 0)
            delete m_list->RemoveItem(static_cast<int32>(0));
        update_empty_label();
        update_buttons();
        return;
    case kMsgDownloadSync: {
        auto id = message->GetUInt64("id", 0);
        if (auto* row = row_for_id(id); row != nullptr) {
            row->update_from(*message);
            m_list->InvalidateItem(m_list->IndexOf(row));
        } else {
            m_list->AddItem(new DownloadRow(*message));
        }
        update_empty_label();
        update_buttons();
        return;
    }
    case kMsgDownloadGone: {
        if (auto* row = row_for_id(message->GetUInt64("id", 0)); row != nullptr) {
            m_list->RemoveItem(row);
            delete row;
        }
        update_empty_label();
        update_buttons();
        return;
    }
    case kMsgDownloadSelection:
        update_buttons();
        return;
    case kMsgDownloadOpen:
        open_selected();
        return;
    case kMsgDownloadShow:
        show_selected_in_tracker();
        return;
    case kMsgDownloadCancel:
        cancel_selected();
        return;
    default:
        BWindow::MessageReceived(message);
    }
}

bool DownloadsWindow::QuitRequested()
{
    // Tell the Core side to drop the DownloadManager (and with it the FileDownloader observer), so nothing keeps
    // posting to a window that is going away. A fresh one is built the next time Cmd+J is pressed.
    Application::post_to_core([] { Application::the().downloads_window_closed(); });
    return true;
}

}

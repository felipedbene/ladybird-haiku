/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

#include <AK/ByteString.h>

#include <ListItem.h>
#include <String.h>
#include <Window.h>

class BButton;
class BListView;
class BStringView;

namespace Ladybird {

// One row of the downloads list. A BListItem that draws a file name, a progress bar while the transfer is live,
// and a status line (size, speed, or the terminal state). It carries the download's data so the window's action
// buttons -- Open, Show in Tracker, Cancel -- can act on the selected row without a round trip to the Core thread
// for anything but Cancel (which is the engine's to perform).
class DownloadRow final : public BListItem {
public:
    explicit DownloadRow(BMessage const&);

    void update_from(BMessage const&);

    virtual void DrawItem(BView* owner, BRect frame, bool complete = false) override;
    virtual void Update(BView* owner, BFont const* font) override;

    u64 id() const { return m_id; }
    int32 status() const { return m_status; }
    bool is_active() const { return m_active; }
    ByteString const& path() const { return m_path; }
    ByteString const& directory() const { return m_dir; }
    bool completed() const;

private:
    BString status_line() const;

    u64 m_id { 0 };
    ByteString m_name;
    ByteString m_path;
    ByteString m_dir;
    ByteString m_url;
    ByteString m_error;
    int32 m_status { 0 };
    uint64 m_downloaded { 0 };
    bool m_has_total { false };
    uint64 m_total { 0 };
    bool m_has_progress { false };
    double m_progress { 0.0 };
    bool m_has_bps { false };
    uint64 m_bps { 0 };
    bool m_can_resume { false };
    bool m_active { false };
    float m_line_height { 0.0f };
};

// The native Downloads window (Cmd+J). One per application; its own looper thread ([W]). It holds no engine
// pointer: it learns about downloads from BMessages posted by the Core-thread DownloadManager, and sends Cancel
// back to the Core thread through Application::post_to_core(). Open and Show in Tracker are pure Haiku operations
// (BRoster) done on this thread. Closing the window tells the Core side to drop the DownloadManager (and with it
// the FileDownloader observer); reopening builds a fresh one.
class DownloadsWindow final : public BWindow {
public:
    DownloadsWindow();

    virtual void MessageReceived(BMessage*) override;
    virtual bool QuitRequested() override;

private:
    DownloadRow* row_for_id(u64 id) const;
    DownloadRow* selected_row() const;
    void update_buttons();
    void update_empty_label();
    void open_selected();
    void show_selected_in_tracker();
    void cancel_selected();

    BListView* m_list { nullptr };
    BStringView* m_empty { nullptr };
    BButton* m_open_button { nullptr };
    BButton* m_show_button { nullptr };
    BButton* m_cancel_button { nullptr };
};

}

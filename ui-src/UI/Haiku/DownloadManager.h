/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

#include <AK/kmalloc.h>
#include <LibWebView/FileDownloader.h>
#include <UI/Haiku/Messages.h>

#include <Messenger.h>
#include <SupportDefs.h>

class BMessage;

namespace Ladybird {

class DownloadsWindow;

// Core -> DownloadsWindow BMessage codes. Private to this feature: namespace byte 'W' (issue #7 P1 downloads).
enum : uint32 {
    kMsgDownloadSync = four_cc('l', 'b', 'W', 's'),      // upsert one row; all the fields below
    kMsgDownloadGone = four_cc('l', 'b', 'W', 'g'),      // "id" uint64
    kMsgDownloadClear = four_cc('l', 'b', 'W', 'c'),     // drop every row (before a fresh snapshot)
    kMsgDownloadActivate = four_cc('l', 'b', 'W', 'a'),  // bring the window to the front
    // DownloadsWindow-internal (action buttons on the selected row)
    kMsgDownloadOpen = four_cc('l', 'b', 'W', 'O'),
    kMsgDownloadShow = four_cc('l', 'b', 'W', 'T'),
    kMsgDownloadCancel = four_cc('l', 'b', 'W', 'X'),
    kMsgDownloadSelection = four_cc('l', 'b', 'W', 'L'), // BListView selection changed
};

// Puts a FileDownloader::Download onto a BMessage (kMsgDownloadSync). Shared by the Core sender and, by field
// name, the window reader, so the two never disagree about the wire format.
void serialize_download(BMessage&, WebView::FileDownloader::Download const&);

// [C] The Core-thread bridge between the single, Application-owned FileDownloader and the native Downloads window.
// As a FileDownloaderObserver it hears every download add/update/remove and forwards each as a BMessage to the
// window (a BWindow on its own looper thread), exactly the Core -> window direction the WindowModel uses. It owns
// the window the way WindowModel owns its BrowserWindow: it constructs it on the Core thread and never dereferences
// it after Show(), talking to it only through a BMessenger.
class DownloadManager final : public WebView::FileDownloaderObserver {
public:
    AK_ALLOC_WITH_KMALLOC;

    DownloadManager();
    virtual ~DownloadManager() override;

    // First call shows the window; every call brings it to the front and re-sends the current download list.
    void show();

    // FileDownloaderObserver [C]
    virtual void download_added(WebView::FileDownloader::Download const&) override;
    virtual void download_updated(WebView::FileDownloader::Download const&) override;
    virtual void download_removed(u64, WebView::IsPrivate) override;

private:
    void send_snapshot();

    BMessenger m_window;
    DownloadsWindow* m_window_for_show { nullptr }; // used once by show(), never dereferenced afterwards
    bool m_shown { false };
};

}

/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <LibWebView/Application.h>
#include <UI/Haiku/Application.h>
#include <UI/Haiku/DownloadManager.h>
#include <UI/Haiku/DownloadsWindow.h>

#include <AK/ByteString.h>

#include <Message.h>

namespace Ladybird {

void serialize_download(BMessage& message, WebView::FileDownloader::Download const& download)
{
    message.AddUInt64("id", download.id);
    message.AddString("name", ByteString { download.destination.basename() }.characters());
    message.AddString("path", download.destination.string().characters());
    message.AddString("dir", ByteString { download.destination.dirname() }.characters());
    message.AddString("url", download.url.serialize().to_byte_string().characters());
    message.AddInt32("status", static_cast<int32>(download.status));
    message.AddUInt64("downloaded", download.downloaded_size);
    if (download.total_size.has_value())
        message.AddUInt64("total", *download.total_size);
    if (auto progress = download.progress(); progress.has_value())
        message.AddDouble("progress", *progress);
    if (download.bytes_per_second.has_value())
        message.AddUInt64("bps", *download.bytes_per_second);
    message.AddBool("can_resume", download.can_resume);
    message.AddBool("active", WebView::FileDownloader::status_is_active(download.status));
    if (download.error.has_value())
        message.AddString("error", download.error->to_byte_string().characters());
}

DownloadManager::DownloadManager()
{
    VERIFY(Application::is_core_thread());
    // Constructed off its looper thread, as every window here is (WindowModel::WindowModel). The looper starts in
    // DownloadsWindow::Show(), driven from show() below.
    auto* window = new DownloadsWindow();
    m_window = BMessenger(window);
    m_window_for_show = window;
}

DownloadManager::~DownloadManager()
{
    VERIFY(Application::is_core_thread());
    // The base FileDownloaderObserver destructor removes this from the FileDownloader's observer list, so no
    // further download_* callback can reach a torn-down window.
}

void DownloadManager::show()
{
    VERIFY(Application::is_core_thread());
    if (!m_shown) {
        m_shown = true;
        // The only dereference of the BWindow from the Core thread: before its looper runs, nothing races it.
        exchange(m_window_for_show, nullptr)->Show();
    } else if (m_window.IsValid()) {
        BMessage activate(kMsgDownloadActivate);
        m_window.SendMessage(&activate);
    }
    send_snapshot();
}

void DownloadManager::send_snapshot()
{
    if (!m_window.IsValid())
        return;
    BMessage clear(kMsgDownloadClear);
    m_window.SendMessage(&clear);
    for (auto const& download : WebView::Application::the().file_downloader().downloads()) {
        BMessage sync(kMsgDownloadSync);
        serialize_download(sync, download);
        m_window.SendMessage(&sync);
    }
}

void DownloadManager::download_added(WebView::FileDownloader::Download const& download)
{
    if (!m_window.IsValid())
        return;
    BMessage sync(kMsgDownloadSync);
    serialize_download(sync, download);
    m_window.SendMessage(&sync);
}

void DownloadManager::download_updated(WebView::FileDownloader::Download const& download)
{
    download_added(download); // the window upserts by id, so an update is the same wire message as an add
}

// FileDownloaderObserver::download_removed gained an IsPrivate argument at the tag. The on-disk Downloads window
// upserts/removes by id regardless of privacy, so the row is dropped either way.
void DownloadManager::download_removed(u64 id, WebView::IsPrivate)
{
    if (!m_window.IsValid())
        return;
    BMessage gone(kMsgDownloadGone);
    gone.AddUInt64("id", id);
    m_window.SendMessage(&gone);
}

}

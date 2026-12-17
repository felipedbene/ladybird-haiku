/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

#include <Messenger.h>
#include <Window.h>

class BTextControl;
class BTextView;

namespace Ladybird {

// The JavaScript console for one browser window (issue #7, Command+Option+J). Like every chrome window it runs on
// its own BLooper thread and touches only BViews: it shows the active tab's console output (log / info / warn /
// error / trace, forwarded from the Core thread by the BrowserWindow) and offers a prompt whose input is posted
// back to the BrowserWindow, which runs it in the page and posts the result here. It never holds a LibWebView
// object; everything crosses as a BMessage.
//
// Lifetime: the BrowserWindow owns exactly one ConsoleWindow for its whole life. Closing it from its title bar
// only hides it (QuitRequested returns false); the BrowserWindow destroys it for real with Quit().
class ConsoleWindow final : public BWindow {
public:
    ConsoleWindow(BRect frame, BMessenger owner);
    virtual ~ConsoleWindow() override;

    virtual void MessageReceived(BMessage*) override;
    virtual bool QuitRequested() override;

private:
    void submit_input();
    void append_line(char const* level, char const* text, int32 kind);

    BMessenger m_owner; // the BrowserWindow that runs script in the page and forwards console output
    BTextView* m_log { nullptr };
    BTextControl* m_input { nullptr };
};

}

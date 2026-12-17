/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

#include <Messenger.h>
#include <Window.h>

class BTextControl;

namespace Ladybird {

// A small modal window that collects a profile name and posts kMsgNewProfileWindow (with a "profile" string) back
// to the browser window that opened it. [W] only: it is its own BWindow looper and touches no LibWebView object;
// the actual process launch happens on the Core thread in Application::launch_profile_window(). It deletes itself
// on Quit() like any BWindow.
class ProfilePrompt final : public BWindow {
public:
    explicit ProfilePrompt(BMessenger target);

    virtual void MessageReceived(BMessage*) override;

private:
    void submit();

    BMessenger m_target;
    BTextControl* m_field { nullptr };
};

}

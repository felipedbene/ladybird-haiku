/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

#include <View.h>

class BButton;
class BMessage;
class BStringView;

namespace Ladybird {

// The crash screen shown over a tab whose WebContent process has died. [W] only: a plain BView the window parents
// to the crashed tab's PageView and sizes to it, so it hides the abandoned last frame. In the non-headless path
// LibWebView draws no crash page of its own; it abandons the page and reports the state through
// on_crash_overlay_state_change (ViewImplementation.cpp set_crash_state), so the chrome owns the overlay, the way
// UI/Qt's WebContentView does. The Reload button posts kMsgReloadOrStop to the window, whose handler reloads the
// current tab -- ViewImplementation::reload() retries the navigation the crash cut short.
class CrashOverlay final : public BView {
public:
    // reload_message is posted to the window when Reload is pressed; the BButton takes ownership of it.
    explicit CrashOverlay(BMessage* reload_message);

    void set_failed_url(char const* url);

private:
    BStringView* m_url_label { nullptr };
    BButton* m_reload_button { nullptr };
};

}

/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

#include <AK/Types.h>

// Haiku Hub connection -- deferred scaffold.
//
// Upstream 2026.51.1 routes extensions, actions, context/application menus, search-suggestion fetches, settings
// sync and history-removal notifications through a separate "Hub" process the UI talks to over IPC
// (UI/Qt/HubConnection.{h,cpp}, built on Hub/HubClientEndpoint + Hub/HubServerEndpoint). See
// docs/evidence/catchup/chrome/api-changes.md section 4: the Hub is a NEW subsystem and is NOT required for
// bin/Ladybird to open and browse -- the Haiku Application (UI/Haiku/Application.cpp::create_stores) builds its
// bookmark/session/favicon stores directly from WebView::Application::profile().paths(), which the engine still
// resolves without a Hub.
//
// A faithful port modelled on UI/Qt/HubConnection.cpp needs the generated Hub IPC endpoints and a Hub executable
// built for Haiku arm64 (hub_executable_path()); that availability is a core/build-group concern. Until it lands
// (tracked under the #51-#58 feature issues), this scaffold never connects: the_if_connected() returns nullptr and
// callers fall back to the non-Hub path. It deliberately pulls in no <Hub/...> headers so the Haiku chrome links
// without the Hub subsystem.

namespace Ladybird {

class HubConnection {
public:
    // No Hub is connected on Haiku yet, so this always returns nullptr and callers take the non-Hub path.
    static HubConnection* the_if_connected() { return nullptr; }

    HubConnection() = delete;
};

}

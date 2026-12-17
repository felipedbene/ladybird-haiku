/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <UI/Haiku/Application.h>
#include <UI/Haiku/Dialogs.h>
#include <UI/Haiku/GeolocationProviderHaiku.h>

#include <Application.h>

namespace Ladybird {

GeolocationProviderHaiku* GeolocationProviderHaiku::s_instance = nullptr;

ErrorOr<NonnullOwnPtr<GeolocationProviderHaiku>> GeolocationProviderHaiku::create()
{
    return adopt_own(*new GeolocationProviderHaiku);
}

GeolocationProviderHaiku::GeolocationProviderHaiku()
{
    s_instance = this;
}

GeolocationProviderHaiku::~GeolocationProviderHaiku()
{
    if (s_instance == this)
        s_instance = nullptr;
}

// Put an allow/deny prompt on screen and remember the request until the user answers. The BAlert replies to the
// BApplication (be_app), which routes the answer back here on the Core thread via resolve().
u64 GeolocationProviderHaiku::begin_prompt(SuccessCallback on_success, ErrorCallback on_error)
{
    VERIFY(Application::is_core_thread());
    auto id = m_next_id++;
    auto panel = show_geolocation(BMessenger(be_app), 0, id, "", "A site wants to use your location.");
    m_requests.set(id, Request { move(on_success), move(on_error), panel });
    return id;
}

ErrorOr<GeolocationProviderHaiku::RequestId, Core::GeolocationError> GeolocationProviderHaiku::request_current_position(SuccessCallback on_success, ErrorCallback on_error)
{
    return begin_prompt(move(on_success), move(on_error));
}

ErrorOr<GeolocationProviderHaiku::WatchId, Core::GeolocationError> GeolocationProviderHaiku::start_watching_position(SuccessCallback on_success, ErrorCallback on_error)
{
    // Haiku serves no position updates, so a watch resolves once from the prompt and then holds; stop_watching_position
    // takes any still-open prompt down.
    return begin_prompt(move(on_success), move(on_error));
}

void GeolocationProviderHaiku::cancel_current_position_request(RequestId id)
{
    dismiss(id);
}

void GeolocationProviderHaiku::stop_watching_position(WatchId id)
{
    dismiss(id);
}

// The page withdrew the request: forget it and take any open prompt down. No callback is invoked -- nothing is waiting.
void GeolocationProviderHaiku::dismiss(u64 id)
{
    VERIFY(Application::is_core_thread());
    auto request = m_requests.take(id);
    if (!request.has_value())
        return;
    if (request->panel.IsValid())
        request->panel.SendMessage(B_QUIT_REQUESTED);
}

void GeolocationProviderHaiku::resolve(u64 id, bool allowed)
{
    VERIFY(Application::is_core_thread());
    auto request = m_requests.take(id);
    if (!request.has_value())
        return;

    if (!allowed) {
        request->on_error(Core::GeolocationError { Core::GeolocationError::Type::PermissionDenied, "The user denied permission to use your location"_string });
        return;
    }

    // Permission granted. Haiku has no location sensor, and the engine's native-provider success path discards the
    // coordinates a provider returns (LibWeb Geolocation.cpp acquire_position_from_page, upstream FIXME), so there is
    // no real position to deliver -- report it cleanly rather than inventing one.
    request->on_error(Core::GeolocationError { Core::GeolocationError::Type::PositionUnavailable, "No location source is available on this system"_string });
}

static ErrorOr<NonnullOwnPtr<Core::GeolocationProvider>> create_geolocation_provider_haiku()
{
    return GeolocationProviderHaiku::create();
}

static bool is_haiku_geolocation_available()
{
    // There is no sensor, but the native consent prompt makes geolocation usable, so the feature is offered rather than
    // hidden. Without this, WebView::Settings forces geolocation off and every request is denied unseen.
    return true;
}

void install_haiku_geolocation_provider()
{
    Core::GeolocationProvider::set_provider_functions(create_geolocation_provider_haiku, is_haiku_geolocation_available);
}

}

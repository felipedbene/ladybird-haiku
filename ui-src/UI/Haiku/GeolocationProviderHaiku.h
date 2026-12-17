/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

#include <AK/HashMap.h>
#include <AK/NonnullOwnPtr.h>
#include <LibCore/GeolocationProvider.h>

#include <Messenger.h>

namespace Ladybird {

// Geolocation for the native Haiku chrome. Haiku has no system location service, so this provider does not read a
// sensor: it reports itself available (so WebView::Settings can enable geolocation at all -- Settings gates the
// feature on Core::GeolocationProvider::is_available()), gathers the user's consent through a native allow/deny
// BAlert, and then answers POSITION_UNAVAILABLE on allow (there is no location source) or PERMISSION_DENIED on deny.
// Mirrors the per-UI provider pattern of UI/Qt/GeolocationProviderQt.
//
// Threading: request/cancel run on the Core thread (WebView::Application calls the provider there). The BAlert is
// asynchronous and replies to the BApplication, which hands the answer back to the Core thread through
// Application::post_to_core before resolve() invokes the stored callbacks.
class GeolocationProviderHaiku final : public Core::GeolocationProvider {
public:
    AK_ALLOC_WITH_KMALLOC;

    static ErrorOr<NonnullOwnPtr<GeolocationProviderHaiku>> create();
    GeolocationProviderHaiku();
    virtual ~GeolocationProviderHaiku() override;

    virtual ErrorOr<RequestId, Core::GeolocationError> request_current_position(SuccessCallback, ErrorCallback) override;
    virtual void cancel_current_position_request(RequestId) override;
    virtual ErrorOr<WatchId, Core::GeolocationError> start_watching_position(SuccessCallback, ErrorCallback) override;
    virtual void stop_watching_position(WatchId) override;

    // The BApplication posts the prompt's answer here through Application::post_to_core, so it runs on the Core thread.
    void resolve(u64 id, bool allowed);

    // Set to the live provider for the BApplication reply handler to reach; cleared on destruction.
    static GeolocationProviderHaiku* s_instance;

private:
    struct Request {
        SuccessCallback on_success;
        ErrorCallback on_error;
        BMessenger panel; // the open BAlert, so a cancel can take it down
    };

    u64 begin_prompt(SuccessCallback, ErrorCallback);
    void dismiss(u64 id);

    HashMap<u64, Request> m_requests;
    u64 m_next_id { 1 };
};

void install_haiku_geolocation_provider();

}

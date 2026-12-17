/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

// Deferred scaffold -- see HubConnection.h for why the Haiku chrome does not connect to a Hub yet. The full
// IPC-backed connection (modelled on UI/Qt/HubConnection.cpp) lands under the #51-#58 feature issues, once a Hub
// executable and its generated endpoints are built for Haiku arm64.

#include <UI/Haiku/HubConnection.h>

namespace Ladybird {

// Intentionally empty: every member of HubConnection is inline in the header.

}

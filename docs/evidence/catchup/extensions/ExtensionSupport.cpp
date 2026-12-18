/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

// The Haiku front end for the WebExtensions runtime (issue #51).
//
// The runtime itself lives in WebView::Application (m_extension_registry, built in initialize_extensions()) and in
// the engine's liblagom-webview Rust crate; it needs no Hub. What was missing was a native chrome: these
// WebView::Application virtual overrides turn the engine's extension prompts, notices and toolbar changes into
// Haiku dialogs and toolbar buttons, and the public helpers are the entry points the browser windows hand to
// Application::post_to_core() for the user's install / click / manage actions.
//
// Threading: every function here runs on the Core thread [C] (the overrides are called by the engine, the helpers
// arrive through post_to_core()). They reach a window only through its BMessenger, via WindowModel, exactly as the
// threading contract in Application.h requires.

#include <AK/String.h>
#include <AK/StringBuilder.h>
#include <LibURL/URL.h>
#include <LibWebView/Application.h>
#include <LibWebView/Extension.h>
#include <LibWebView/ExtensionRegistry.h>
#include <LibWebView/ViewImplementation.h>
#include <UI/Haiku/Application.h>
#include <UI/Haiku/ExtensionMessages.h>
#include <UI/Haiku/WindowModel.h>

#include <Message.h>

namespace Ladybird {

// Lays the groups of what an extension may do out as one block of plain text for a BAlert, the same words the
// about:extensions page shows.
static ByteString flatten_permission_groups(Vector<WebView::ExtensionPermissionGroup> const& groups)
{
    StringBuilder builder;
    for (auto const& group : groups) {
        if (!builder.is_empty())
            builder.append('\n');
        if (!group.heading.is_empty())
            builder.appendff("{}\n", group.heading);
        for (auto const& line : group.lines)
            builder.appendff("  \u2022 {}\n", line);
    }
    return builder.to_byte_string();
}

void Application::broadcast_extension_toolbar(u64 only_window_id)
{
    BMessage message(kMsgExtListChanged);

    for (auto const& extension : extension_registry().extensions()) {
        if (!extension->is_loaded() || !extension->has_browser_action())
            continue;

        message.AddString("id", extension->id().to_byte_string().characters());
        message.AddString("name", extension->name().to_byte_string().characters());

        auto state = extension->action_state({});
        bool has_popup = state.has_value() && state->popup_url_path.has_value();
        message.AddBool("hasPopup", has_popup);
        message.AddBool("hasOptions", extension->options_url().has_value());

        int32 icon_width = 0;
        int32 icon_height = 0;
        if (state.has_value() && !state->icon_rgba.is_empty()
            && state->icon_width > 0 && state->icon_height > 0
            && state->icon_rgba.size() >= static_cast<size_t>(state->icon_width) * state->icon_height * 4) {
            icon_width = static_cast<int32>(state->icon_width);
            icon_height = static_cast<int32>(state->icon_height);
            message.AddInt32("iw", icon_width);
            message.AddInt32("ih", icon_height);
            message.AddData("icon", B_RAW_TYPE, state->icon_rgba.data(), static_cast<ssize_t>(state->icon_rgba.size()));
        } else {
            // Keep every parallel field index-aligned with "id" even when the extension set no action icon.
            message.AddInt32("iw", 0);
            message.AddInt32("ih", 0);
            message.AddData("icon", B_RAW_TYPE, "", 0);
        }
    }

    for (auto& entry : m_windows) {
        if (only_window_id != 0 && entry.key != only_window_id)
            continue;
        BMessage copy(message);
        entry.value->send_to_window(copy);
    }
}

void Application::extensions_did_change()
{
    broadcast_extension_toolbar();
}

void Application::show_extension_install_prompt(WebView::ExtensionInstallPrompt const& prompt)
{
    auto* window = active_window_if_any();
    if (!window) {
        // No window to confirm in: decline rather than install silently.
        answer_extension_install(prompt.request_id, false);
        return;
    }

    StringBuilder body;
    if (!prompt.intro.is_empty())
        body.appendff("{}\n\n", prompt.intro);
    body.append(flatten_permission_groups(prompt.groups));
    if (!prompt.kept_intro.has_value() && prompt.kept_groups.is_empty()) {
        // nothing extra
    } else {
        if (prompt.kept_intro.has_value())
            body.appendff("\n{}\n", *prompt.kept_intro);
        body.append(flatten_permission_groups(prompt.kept_groups));
    }
    if (!prompt.notice.is_empty())
        body.appendff("\n{}", prompt.notice);

    BMessage message(kMsgExtInstallPrompt);
    message.AddUInt64("request", prompt.request_id);
    message.AddString("title", prompt.title.to_byte_string().characters());
    message.AddString("version", prompt.version_line.to_byte_string().characters());
    message.AddString("body", body.to_byte_string().characters());
    message.AddBool("signed", prompt.is_signed);
    message.AddBool("update", prompt.is_update);
    window->send_to_window(message);
}

void Application::show_extension_permission_prompt(WebView::ExtensionPermissionPrompt const& prompt)
{
    auto* window = active_window_if_any();
    if (!window) {
        answer_extension_permission_prompt(prompt.request_id, false);
        return;
    }

    StringBuilder body;
    if (!prompt.intro.is_empty())
        body.appendff("{}\n\n", prompt.intro);
    body.append(flatten_permission_groups(prompt.groups));

    BMessage message(kMsgExtPermPrompt);
    message.AddUInt64("request", prompt.request_id);
    message.AddString("title", prompt.title.to_byte_string().characters());
    message.AddString("body", body.to_byte_string().characters());
    window->send_to_window(message);
}

void Application::show_extension_notice(String const& title, String const& text)
{
    auto* window = active_window_if_any();
    if (!window) {
        warnln("{}: {}", title, text);
        return;
    }
    BMessage message(kMsgExtNotice);
    message.AddString("title", title.to_byte_string().characters());
    message.AddString("text", text.to_byte_string().characters());
    window->send_to_window(message);
}

void Application::choose_extension_to_install()
{
    auto* window = active_window_if_any();
    if (!window) {
        warnln("No browser window is open to install an extension into");
        return;
    }
    BMessage message(kMsgExtChooseInstall);
    window->send_to_window(message);
}

// ---- entry points the windows hand to post_to_core() ----

void Application::extension_install_from_file(ByteString path)
{
    VERIFY(is_core_thread());
    begin_extension_install(path);
}

void Application::extension_answer_install(u64 request_id, bool accepted)
{
    VERIFY(is_core_thread());
    answer_extension_install(request_id, accepted);
}

void Application::extension_answer_permission(u64 request_id, bool accepted)
{
    VERIFY(is_core_thread());
    answer_extension_permission_prompt(request_id, accepted);
}

void Application::extension_button_clicked(ByteString id)
{
    VERIFY(is_core_thread());
    auto view = active_web_view();
    if (!view.has_value())
        return;
    if (auto result = open_extension_popup(*view, id); result.is_error())
        warnln("Could not open the popup of the extension {}: {}", id, result.error());
}

void Application::extension_open_options(ByteString id)
{
    VERIFY(is_core_thread());
    for (auto const& extension : extension_registry().extensions()) {
        if (extension->id() == id.view() && extension->is_loaded() && extension->options_url().has_value()) {
            if (auto* window = active_window_if_any())
                window->new_tab_from_url(*extension->options_url(), Web::HTML::ActivateTab::Yes);
            return;
        }
    }
}

void Application::open_extensions_manager()
{
    VERIFY(is_core_thread());
    auto url = URL::about("extensions"sv);
    auto* window = active_window_if_any();
    if (!window)
        window = &new_window({ url });
    else if (!window->activate_tab_with_url(url))
        window->new_tab_from_url(url, Web::HTML::ActivateTab::Yes);
}

}

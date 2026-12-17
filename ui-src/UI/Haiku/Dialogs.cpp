/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <UI/Haiku/Dialogs.h>
#include <UI/Haiku/Messages.h>

#include <Alert.h>
#include <Button.h>
#include <ColorControl.h>
#include <Invoker.h>
#include <LayoutBuilder.h>
#include <String.h>
#include <StringView.h>
#include <TextControl.h>
#include <Window.h>

#include <Entry.h>
#include <FilePanel.h>
#include <Message.h>
#include <Node.h>

#include <AK/Vector.h>

namespace Ladybird {

static BString title_for(char const* origin)
{
    BString title;
    title << (origin && *origin ? origin : "Ladybird") << " says";
    return title;
}

BMessenger show_alert(BMessenger target, u64 tab_id, u64 dialog_id, char const* origin, char const* message)
{
    auto* alert = new BAlert(title_for(origin).String(), message, "OK", nullptr, nullptr, B_WIDTH_AS_USUAL, B_INFO_ALERT);
    alert->SetShortcut(0, B_ESCAPE);
    BMessage reply(kMsgAlertClosed);
    reply.AddUInt64("tab", tab_id);
    reply.AddUInt64("dialog", dialog_id);
    BMessenger panel(alert);
    alert->Go(new BInvoker(new BMessage(reply), target)); // asynchronous: replies, then deletes itself
    return panel;
}

BMessenger show_confirm(BMessenger target, u64 tab_id, u64 dialog_id, char const* origin, char const* message)
{
    auto* alert = new BAlert(title_for(origin).String(), message, "Cancel", "OK", nullptr, B_WIDTH_AS_USUAL, B_IDEA_ALERT);
    alert->SetShortcut(0, B_ESCAPE);
    BMessage reply(kMsgConfirmClosed); // BAlert adds "which": 0 = Cancel, 1 = OK
    reply.AddUInt64("tab", tab_id);
    reply.AddUInt64("dialog", dialog_id);
    BMessenger panel(alert);
    alert->Go(new BInvoker(new BMessage(reply), target));
    return panel;
}

// A site's request to use the Geolocation API. Allow/Deny, default Deny so an ignored prompt never leaks a
// position. Asynchronous like the other panels: it replies kMsgGeolocationClosed (BAlert adds "which": 0 = Deny,
// 1 = Allow) and deletes itself. Returns a messenger to the panel so an abandoned request can take it down.
BMessenger show_geolocation(BMessenger target, u64 tab_id, u64 dialog_id, char const* origin, char const* message)
{
    (void)origin;
    auto* alert = new BAlert("Location Request", message, "Deny", "Allow", nullptr, B_WIDTH_AS_USUAL, B_IDEA_ALERT);
    alert->SetShortcut(0, B_ESCAPE); // Escape dismisses to Deny
    BMessage reply(kMsgGeolocationClosed);
    reply.AddUInt64("tab", tab_id);
    reply.AddUInt64("dialog", dialog_id);
    BMessenger panel(alert);
    alert->Go(new BInvoker(new BMessage(reply), target));
    return panel;
}

namespace {

// window.prompt(): BAlert has no text field, so a small titled window. Replies exactly once.
class PromptWindow final : public BWindow {
public:
    enum : uint32 {
        kMsgOk = four_cc('l', 'b', 'P', 'o'),
        kMsgCancel = four_cc('l', 'b', 'P', 'x'),
    };

    PromptWindow(BMessenger target, u64 tab_id, u64 dialog_id, char const* origin, char const* message, char const* default_text)
        : BWindow(BRect(200, 200, 620, 320), title_for(origin).String(), B_TITLED_WINDOW_LOOK, B_FLOATING_ALL_WINDOW_FEEL,
              B_NOT_ZOOMABLE | B_NOT_MINIMIZABLE | B_AUTO_UPDATE_SIZE_LIMITS | B_ASYNCHRONOUS_CONTROLS | B_CLOSE_ON_ESCAPE)
        , m_target(target)
        , m_tab_id(tab_id)
        , m_dialog_id(dialog_id)
    {
        m_text = new BTextControl("prompt text", nullptr, default_text, nullptr);
        auto* ok = new BButton("ok", "OK", new BMessage(kMsgOk));
        auto* cancel = new BButton("cancel", "Cancel", new BMessage(kMsgCancel));
        BLayoutBuilder::Group<>(this, B_VERTICAL, B_USE_DEFAULT_SPACING)
            .SetInsets(B_USE_WINDOW_SPACING)
            .Add(new BStringView("prompt message", message))
            .Add(m_text)
            .AddGroup(B_HORIZONTAL)
                .AddGlue()
                .Add(cancel)
                .Add(ok)
            .End();
        SetDefaultButton(ok);
        m_text->MakeFocus(true);
        CenterOnScreen();
    }

    virtual void MessageReceived(BMessage* message) override
    {
        switch (message->what) {
        case kMsgOk:
            reply(true);
            Quit();
            return;
        case kMsgCancel:
            reply(false);
            Quit();
            return;
        default:
            BWindow::MessageReceived(message);
        }
    }

    // Close box, Escape (B_CLOSE_ON_ESCAPE) and an early dismissal from the Core thread all come here.
    virtual bool QuitRequested() override
    {
        reply(false);
        return true;
    }

private:
    void reply(bool accepted)
    {
        if (m_replied)
            return;
        m_replied = true;
        BMessage message(kMsgPromptClosed);
        message.AddUInt64("tab", m_tab_id);
        message.AddUInt64("dialog", m_dialog_id);
        message.AddBool("accepted", accepted);
        message.AddString("text", m_text->Text());
        m_target.SendMessage(&message);
    }

    BMessenger m_target;
    u64 m_tab_id { 0 };
    u64 m_dialog_id { 0 };
    BTextControl* m_text { nullptr };
    bool m_replied { false };
};

}

BMessenger show_prompt(BMessenger target, u64 tab_id, u64 dialog_id, char const* origin, char const* message, char const* default_text)
{
    auto* window = new PromptWindow(target, tab_id, dialog_id, origin, message, default_text);
    BMessenger panel(window);
    window->Show();
    return panel;
}

namespace {

// <input type=color>. A BColorControl in a small window, asynchronous like the JS dialogs: it posts a
// live kMsgColorPickerChanged on every edit (so the page's `input` event fires while the user picks) and
// one kMsgColorPickerClosed when dismissed. Replies for the close exactly once.
class ColorPickerWindow final : public BWindow {
public:
    enum : uint32 {
        kMsgControlChanged = four_cc('l', 'b', 'K', 'h'),
        kMsgOk = four_cc('l', 'b', 'K', 'o'),
        kMsgCancel = four_cc('l', 'b', 'K', 'x'),
    };

    ColorPickerWindow(BMessenger target, u64 tab_id, u64 picker_id, rgb_color initial)
        : BWindow(BRect(200, 200, 560, 420), "Ladybird", B_TITLED_WINDOW_LOOK, B_FLOATING_ALL_WINDOW_FEEL,
              B_NOT_ZOOMABLE | B_NOT_MINIMIZABLE | B_AUTO_UPDATE_SIZE_LIMITS | B_ASYNCHRONOUS_CONTROLS | B_CLOSE_ON_ESCAPE)
        , m_target(target)
        , m_tab_id(tab_id)
        , m_picker_id(picker_id)
    {
        m_control = new BColorControl(BPoint(0, 0), B_CELLS_32x8, 8.0f, "color", new BMessage(kMsgControlChanged));
        m_control->SetValue(initial);
        auto* ok = new BButton("ok", "OK", new BMessage(kMsgOk));
        auto* cancel = new BButton("cancel", "Cancel", new BMessage(kMsgCancel));
        BLayoutBuilder::Group<>(this, B_VERTICAL, B_USE_DEFAULT_SPACING)
            .SetInsets(B_USE_WINDOW_SPACING)
            .Add(m_control)
            .AddGroup(B_HORIZONTAL)
                .AddGlue()
                .Add(cancel)
                .Add(ok)
            .End();
        SetDefaultButton(ok);
        CenterOnScreen();
    }

    virtual void MessageReceived(BMessage* message) override
    {
        switch (message->what) {
        case kMsgControlChanged:
            send_color(kMsgColorPickerChanged, false);
            return;
        case kMsgOk:
            send_color(kMsgColorPickerClosed, true);
            m_replied = true;
            Quit();
            return;
        case kMsgCancel:
            reply_cancelled();
            Quit();
            return;
        default:
            BWindow::MessageReceived(message);
        }
    }

    // Close box, Escape (B_CLOSE_ON_ESCAPE) and an early dismissal from the Core thread all come here.
    virtual bool QuitRequested() override
    {
        reply_cancelled();
        return true;
    }

private:
    void send_color(uint32 what, bool accepted)
    {
        rgb_color color = m_control->ValueAsColor();
        BMessage message(what);
        message.AddUInt64("tab", m_tab_id);
        message.AddUInt64("picker", m_picker_id);
        if (what == kMsgColorPickerClosed)
            message.AddBool("accepted", accepted);
        message.AddInt32("r", color.red);
        message.AddInt32("g", color.green);
        message.AddInt32("b", color.blue);
        m_target.SendMessage(&message);
    }

    void reply_cancelled()
    {
        if (m_replied)
            return;
        m_replied = true;
        BMessage message(kMsgColorPickerClosed);
        message.AddUInt64("tab", m_tab_id);
        message.AddUInt64("picker", m_picker_id);
        message.AddBool("accepted", false);
        m_target.SendMessage(&message);
    }

    BMessenger m_target;
    u64 m_tab_id { 0 };
    u64 m_picker_id { 0 };
    BColorControl* m_control { nullptr };
    bool m_replied { false };
};

}

BMessenger show_color_picker(BMessenger target, u64 tab_id, u64 picker_id, uint8 r, uint8 g, uint8 b)
{
    rgb_color initial = { r, g, b, 255 };
    auto* window = new ColorPickerWindow(target, tab_id, picker_id, initial);
    BMessenger panel(window);
    window->Show();
    return panel;
}

void show_quit_confirmation(BMessenger target, char const* reason)
{
    auto* alert = new BAlert("Quit Ladybird?", reason, "Cancel", "Quit", nullptr, B_WIDTH_AS_USUAL, B_WARNING_ALERT);
    alert->SetShortcut(0, B_ESCAPE);
    alert->Go(new BInvoker(new BMessage(kMsgQuitConfirmed), target)); // "which": 1 = Quit
}

namespace {

// Honors the <input> accept attribute. The hook hands over concrete MIME types and extensions plus the three
// broad categories (audio/image/video); a ref passes if its extension matches, or its sniffed MIME type matches
// a listed type or category. Directories always pass so the user can navigate, an empty accept list passes
// everything, and a not-yet-sniffed (null) MIME type is never used to reject -- a matching file is never hidden.
class AcceptRefFilter final : public BRefFilter {
public:
    explicit AcceptRefFilter(BMessage const& request)
    {
        char const* value = nullptr;
        for (int32 i = 0; request.FindString("ext", i, &value) == B_OK; ++i)
            m_extensions.append(BString(value));
        for (int32 i = 0; request.FindString("mime", i, &value) == B_OK; ++i)
            m_mime_types.append(BString(value));
        int32 category = 0;
        for (int32 i = 0; request.FindInt32("cat", i, &category) == B_OK; ++i)
            m_categories.append(category);
        m_has_filter = !m_extensions.is_empty() || !m_mime_types.is_empty() || !m_categories.is_empty();
    }

    virtual bool Filter(entry_ref const* ref, BNode* node, struct stat_beos*, char const* mime_type) override
    {
        if (node != nullptr && node->IsDirectory())
            return true;
        if (!m_has_filter)
            return true;

        BString name(ref->name);
        for (auto const& extension : m_extensions) {
            BString suffix(".");
            suffix += extension;
            if (name.IEndsWith(suffix))
                return true;
        }

        if (mime_type != nullptr) {
            BString type(mime_type);
            for (auto const& listed : m_mime_types) {
                if (type.ICompare(listed) == 0)
                    return true;
                if (listed.EndsWith("/*")) {
                    BString prefix(listed);
                    prefix.Truncate(prefix.Length() - 1); // "type/*" -> "type/"
                    if (type.IStartsWith(prefix))
                        return true;
                }
            }
            for (auto category : m_categories) {
                char const* prefix = category == 0 ? "audio/" : category == 1 ? "image/" : category == 2 ? "video/" : "";
                if (prefix[0] != '\0' && type.IStartsWith(prefix))
                    return true;
            }
        }
        return false;
    }

private:
    AK::Vector<BString> m_extensions;
    AK::Vector<BString> m_mime_types;
    AK::Vector<int32> m_categories;
    bool m_has_filter { false };
};

}

// The BFilePanel adopts the OK BMessage (deleted with the panel); it does not own its ref filter, so the
// window keeps and deletes that. One picker per window, so no id is needed to route the reply back.
FilePicker show_file_picker(BMessenger target, BMessage const& request)
{
    auto multiple = request.GetBool("multiple", false);

    auto* reply = new BMessage(kMsgFilePicked);
    reply->AddUInt64("tab", request.GetUInt64("tab", 0));
    reply->AddUInt64("picker", request.GetUInt64("picker", 0));

    auto* filter = new AcceptRefFilter(request);
    auto* panel = new BFilePanel(B_OPEN_PANEL, &target, nullptr, B_FILE_NODE, multiple, reply, filter, false, true);
    panel->SetButtonLabel(B_DEFAULT_BUTTON, multiple ? "Select" : "Open");
    panel->Show();

    return { panel, filter };
}

}

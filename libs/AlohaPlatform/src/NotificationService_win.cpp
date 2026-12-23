// SPDX-License-Identifier: GPL-3.0-or-later
// G65, 09 §2 — toasts through WinRT. Windows shows them only for an app it
// knows by its AUMID, which is what the installer's Start menu shortcut is
// for. A copy run from the zip is not known, and gets the tray balloon.
#include <unknwn.h>
#include <windows.h>

#include <winrt/Windows.Data.Xml.Dom.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.UI.Notifications.h>

#include "aloha/platform/AppIdentity.h"
#include "aloha/platform/NotificationService.h"
#include "aloha/platform/TrayService.h"

#include "ToastXml.h"

#include <QCoreApplication>
#include <QHash>
#include <QPointer>

#include <utility>

namespace aloha::platform {
namespace {

namespace toasts = winrt::Windows::UI::Notifications;

constexpr auto kGroup = L"aloha";

winrt::hstring wide(const QString& text)
{
    return winrt::hstring(text.toStdWString());
}

/// Which button was pressed ("" for the toast itself), and what was typed in
/// its field.
std::pair<QString, QString> pressed(const winrt::Windows::Foundation::IInspectable& arguments)
{
    try {
        const auto args = arguments.try_as<toasts::ToastActivatedEventArgs>();
        if (!args) {
            return {};
        }
        const winrt::hstring id = args.Arguments();
        winrt::hstring text;
        if (const auto typed = args.UserInput(); typed && !id.empty() && typed.HasKey(id)) {
            text = winrt::unbox_value_or<winrt::hstring>(typed.Lookup(id), L"");
        }
        return {QString::fromWCharArray(id.c_str(), static_cast<qsizetype>(id.size())),
                QString::fromWCharArray(text.c_str(), static_cast<qsizetype>(text.size()))};
    } catch (const winrt::hresult_error&) {
        return {};
    }
}

class WindowsNotificationService final : public NotificationService {
public:
    explicit WindowsNotificationService(TrayService* tray)
        : appId_(wide(QString::fromLatin1(kAppId))),
          notifier_(toasts::ToastNotificationManager::CreateToastNotifier(appId_)),
          fallback_(tray)
    {
        // Throws "element not found" for an AUMID no shortcut carries, and
        // create() then falls back to the tray.
        static_cast<void>(notifier_.Setting());
        connect(&fallback_, &NotificationService::activated, this,
                &NotificationService::activated);
    }

    [[nodiscard]] bool available() const override
    {
        try {
            return notifier_.Setting() == toasts::NotificationSetting::Enabled;
        } catch (const winrt::hresult_error&) {
            return false;
        }
    }
    [[nodiscard]] QString unavailableReason() const override
    {
        return available()
            ? QString()
            : QObject::tr("Notifications for Aloha Social are switched off in Windows Settings.");
    }

    void post(const DesktopNotification& n) override
    {
        try {
            winrt::Windows::Data::Xml::Dom::XmlDocument document;
            document.LoadXml(wide(toastXml(n)));
            toasts::ToastNotification toast(document);
            const QString tag = toastTag(n.key);
            toast.Tag(wide(tag));
            toast.Group(kGroup);
            // Comes on a thread of the system's.
            toast.Activated([self = QPointer<WindowsNotificationService>(this), target = n.target,
                             payload = n.payload](const auto&, const auto& arguments) {
                const auto [action, text] = pressed(arguments);
                if (QCoreApplication* app = QCoreApplication::instance()) {
                    QMetaObject::invokeMethod(
                        app,
                        [self, target, payload, action, text] {
                            if (!self) {
                                return;
                            }
                            // The toast itself has no argument, a button has.
                            if (action.isEmpty()) {
                                Q_EMIT self->activated(target);
                            } else {
                                Q_EMIT self->actionTriggered(action, payload, text);
                            }
                        },
                        Qt::QueuedConnection);
                }
            });
            notifier_.Show(toast);
            // A toast nobody holds on to loses its handler.
            shown_.insert(tag, toast);
        } catch (const winrt::hresult_error& error) {
            qWarning("toast failed: 0x%08lx", static_cast<unsigned long>(error.code().value));
            fallback_.post(n);
        }
    }

    void withdraw(const QString& key) override
    {
        fallback_.withdraw(key);
        const QString tag = toastTag(key);
        if (shown_.remove(tag) == 0) {
            return;
        }
        try {
            toasts::ToastNotificationManager::History().Remove(wide(tag), kGroup, appId_);
        } catch (const winrt::hresult_error&) {
            // The person has already dismissed it.
        }
    }

private:
    winrt::hstring appId_;
    toasts::ToastNotifier notifier_;
    TrayNotificationService fallback_;
    QHash<QString, toasts::ToastNotification> shown_;
};

}  // namespace

std::unique_ptr<NotificationService> createWindowsNotificationService(TrayService* tray)
{
    try {
        return std::make_unique<WindowsNotificationService>(tray);
    } catch (const winrt::hresult_error&) {
        return nullptr;
    }
}

}  // namespace aloha::platform

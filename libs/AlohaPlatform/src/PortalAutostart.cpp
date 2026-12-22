// SPDX-License-Identifier: GPL-3.0-or-later
#include "PortalAutostart.h"

#include "PortalRequest.h"

#include <QSettings>

namespace aloha::platform {
namespace {

const QString kInterface = QStringLiteral("org.freedesktop.portal.Background");
const QString kSetting = QStringLiteral("desktop/autostartPortal");

}  // namespace

PortalAutostart::PortalAutostart() : context_(std::make_unique<QObject>()) {}

PortalAutostart::~PortalAutostart() = default;

bool PortalAutostart::available() const
{
    if (!available_) {
        available_ = PortalRequest::offers(kInterface);
    }
    return available_;
}

QString PortalAutostart::unavailableReason() const
{
    return available() ? QString()
                       : QObject::tr("This desktop does not let a Flatpak app open at login.");
}

AutostartService::State PortalAutostart::state() const
{
    return asked_.value_or(QSettings().value(kSetting, false).toBool()) ? State::On : State::Off;
}

bool PortalAutostart::setEnabled(bool enabled, QString* error)
{
    if (!available()) {
        if (error != nullptr) {
            *error = unavailableReason();
        }
        return false;
    }
    asked_ = enabled;
    // A new context drops the answer to an earlier question.
    context_ = std::make_unique<QObject>();
    PortalRequest::call(
        kInterface, QStringLiteral("RequestBackground"), {QString()},
        {{QStringLiteral("reason"), QObject::tr("Aloha Social opens at login, so notifications arrive.")},
         {QStringLiteral("autostart"), enabled},
         {QStringLiteral("commandline"),
          QStringList{QStringLiteral("alohasocial"), backgroundArgument()}},
         {QStringLiteral("dbus-activatable"), false}},
        context_.get(), [this, enabled](bool granted, const QVariantMap& results) {
            asked_.reset();
            const bool on = granted && results.value(QStringLiteral("autostart")).toBool();
            if (!enabled && results.isEmpty()) {
                // No answer at all: it is still as it was.
                answered(QObject::tr("Your desktop did not answer."));
                return;
            }
            QSettings().setValue(kSetting, enabled && on);
            answered(enabled && !on ? QObject::tr("Your desktop did not allow it.") : QString());
        });
    return true;
}

std::unique_ptr<AutostartService> createPortalAutostart()
{
    return std::make_unique<PortalAutostart>();
}

}  // namespace aloha::platform

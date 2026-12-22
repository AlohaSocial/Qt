// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 09 §5 — "Open at login" in a Flatpak, which cannot write the desktop's
// autostart directory: the XDG Background portal does it, after the desktop
// has asked the person where it does that.

#include "aloha/platform/AutostartService.h"

#include <QObject>

#include <optional>

namespace aloha::platform {

class PortalAutostart final : public AutostartService {
public:
    PortalAutostart();
    ~PortalAutostart() override;

    [[nodiscard]] bool available() const override;
    [[nodiscard]] QString unavailableReason() const override;
    /// The portal has no way to ask what it was told, so the last answer is
    /// kept in the app's settings.
    [[nodiscard]] State state() const override;
    /// True when the portal was asked; the answer goes to the handler.
    bool setEnabled(bool enabled, QString* error = nullptr) override;

private:
    /// What was asked for, until the portal answers.
    std::optional<bool> asked_;
    mutable bool available_ = false;
    /// Ends the wait for an answer with this object.
    std::unique_ptr<QObject> context_;
};

}  // namespace aloha::platform

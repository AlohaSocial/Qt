// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// The XDG GlobalShortcuts portal (Plasma 6, GNOME 48 and later): open a
// session, ask for the shortcut — the desktop shows the person a dialog and
// may assign another key — and listen for Activated. Works on Wayland, where
// nothing may grab keys directly, and on X11 alike.

#include "aloha/platform/GlobalShortcut.h"

#include <QDBusObjectPath>
#include <QVariantMap>

namespace aloha::platform {

class PortalGlobalShortcut final : public GlobalShortcut {
    Q_OBJECT
public:
    PortalGlobalShortcut();
    ~PortalGlobalShortcut() override;

    /// True when the desktop was asked: resolved() says what became of it.
    /// Off closes the session, so switching it on again asks again.
    bool setEnabled(bool enabled) override;
    [[nodiscard]] bool available() const override;
    /// The key the desktop assigned, once it has.
    [[nodiscard]] QString keyText() const override;

private Q_SLOTS:
    void onActivated(const QDBusObjectPath& session, const QString& id, qulonglong timestamp,
                     const QVariantMap& options);
    void onSessionClosed();

private:
    void open();
    void bind();
    void close();
    void settle(bool granted);

    QString session_;
    QString assigned_;
    /// Counts the attempts, so a late answer to an earlier one is dropped.
    int attempt_ = 0;
    bool enabled_ = false;
    mutable bool available_ = false;
};

}  // namespace aloha::platform

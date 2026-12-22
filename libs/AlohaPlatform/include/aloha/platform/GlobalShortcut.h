// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// G115, 09 §7 — New Post from anywhere: a system-wide shortcut (⌃⌥N on
// macOS, Ctrl+Alt+N elsewhere), and on macOS a Services entry, "Post to
// Aloha Social", for selected text in any app. Linux goes through the XDG
// GlobalShortcuts portal, where the desktop asks the person and may assign a
// different key; the .desktop file's "New post" action is the fallback.

#include <QObject>
#include <QString>

#include <functional>
#include <memory>

namespace aloha::platform {

class GlobalShortcut : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    /// Registers or releases the shortcut. False when the system refused it
    /// (another app holds the key) or has no way to register one.
    virtual bool setEnabled(bool enabled) = 0;
    [[nodiscard]] virtual bool available() const = 0;
    /// The key as the person should read it ("⌃⌥N", "Ctrl+Alt+N"); on Linux
    /// the one the desktop assigned, once it has.
    [[nodiscard]] virtual QString keyText() const;

    [[nodiscard]] static std::unique_ptr<GlobalShortcut> create();
    /// macOS Services: text or a link sent from another app. Elsewhere a no-op.
    static void installTextService(std::function<void(const QString&)> receive);

Q_SIGNALS:
    void activated();
    /// Linux: the desktop answered after setEnabled(true) — the shortcut is
    /// set up, or the person or the desktop said no.
    void resolved(bool granted);
};

}  // namespace aloha::platform

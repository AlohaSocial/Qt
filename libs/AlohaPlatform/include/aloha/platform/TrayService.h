// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// G66 — 09 §4, 01 §7. The tray presence: an icon in the macOS menu bar or
// the Windows/Linux system tray. A click asks for the popover (a QML window
// the layer above draws); the other click gives a plain menu.
//
// QSystemTrayIcon does the work on all three (NSStatusItem on macOS,
// StatusNotifierItem on Linux where a host exists). GNOME without an
// extension has no tray at all: available() is false and the setting is
// hidden rather than offered.

#include <QList>
#include <QObject>
#include <QRect>
#include <QString>

#include <memory>

namespace aloha::platform {

class TrayService : public QObject {
    Q_OBJECT

public:
    struct MenuItem {
        QString id;
        QString title;
        bool enabled = true;
        bool separatorBefore = false;
    };

    using QObject::QObject;
    ~TrayService() override;

    /// The desktop has somewhere to put an icon.
    [[nodiscard]] virtual bool available() const = 0;
    virtual void setVisible(bool) = 0;
    [[nodiscard]] virtual bool isVisible() const = 0;
    /// Draws the quiet unread dot on the icon when above zero.
    virtual void setUnread(int) = 0;
    virtual void setToolTip(const QString&) = 0;
    /// The right-click menu, rebuilt whole whenever an item changes.
    virtual void setMenu(const QList<MenuItem>&) = 0;
    /// Where the icon is on screen, for placing the popover; empty where
    /// the platform does not say (some Linux trays).
    [[nodiscard]] virtual QRect geometry() const = 0;
    /// A balloon from the icon, for the notification fallback and for
    /// "still running in the tray". False when nothing could be shown.
    virtual bool showMessage(const QString& title, const QString& body) = 0;

    [[nodiscard]] static std::unique_ptr<TrayService> create();

    /// "menuBar" on macOS, "tray" elsewhere: which words Settings uses.
    [[nodiscard]] static QString style();
    /// On macOS closing the last window leaves the app running, as every
    /// Mac app does, and "Close to tray" is not offered. Elsewhere it is a
    /// choice (09 §4).
    [[nodiscard]] static bool closingLastWindowKeepsRunning();
    /// The tray is shown unless the person turns it off: off by default on
    /// macOS, where the Dock carries the badge, on elsewhere.
    [[nodiscard]] static bool shownByDefault();

Q_SIGNALS:
    void popoverRequested();
    void menuTriggered(const QString& id);
    void messageClicked();
};

/// No icon anywhere.
class NullTrayService : public TrayService {
    Q_OBJECT
public:
    using TrayService::TrayService;
    [[nodiscard]] bool available() const override { return false; }
    void setVisible(bool) override {}
    [[nodiscard]] bool isVisible() const override { return false; }
    void setUnread(int) override {}
    void setToolTip(const QString&) override {}
    void setMenu(const QList<MenuItem>&) override {}
    [[nodiscard]] QRect geometry() const override { return {}; }
    bool showMessage(const QString&, const QString&) override { return false; }
};

}  // namespace aloha::platform

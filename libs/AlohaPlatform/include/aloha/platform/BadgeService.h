// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// G114 — 08 §5, 09 §1–§3. The unread count on the app's own icon:
//
//   macOS    the Dock tile's badge, and a Dock menu (QMenu::setAsDockMenu)
//   Windows  a taskbar overlay icon (ITaskbarList3::SetOverlayIcon)
//   Linux    com.canonical.Unity.LauncherEntry, which Ubuntu's dock, KDE's
//            task manager and Dash to Dock read; elsewhere nothing happens
//
// The count is the unread group count the server reports, capped at 99.

#include <QList>
#include <QObject>
#include <QString>

#include <memory>

class QWindow;

namespace aloha::platform {

class BadgeService : public QObject {
    Q_OBJECT

public:
    struct MenuItem {
        QString id;
        QString title;
    };

    using QObject::QObject;
    ~BadgeService() override;

    /// 0 clears the badge.
    virtual void setCount(int) = 0;
    [[nodiscard]] virtual int count() const = 0;
    /// The window whose taskbar button carries the overlay (Windows).
    virtual void setWindow(QWindow*) {}
    /// The Dock menu (macOS); ignored elsewhere.
    virtual void setMenu(const QList<MenuItem>&) {}

    [[nodiscard]] static std::unique_ptr<BadgeService> create();
    /// What the badge reads for a count: "" for none, "99+" above 99.
    [[nodiscard]] static QString label(int count);

Q_SIGNALS:
    void menuTriggered(const QString& id);
};

/// Remembers the count and shows it nowhere.
class NullBadgeService : public BadgeService {
    Q_OBJECT
public:
    using BadgeService::BadgeService;
    void setCount(int n) override { count_ = n; }
    [[nodiscard]] int count() const override { return count_; }

private:
    int count_ = 0;
};

}  // namespace aloha::platform

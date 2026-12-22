// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// G65 — 08 §5, 01 §7. The operating system's own notifications: what the
// app raises from what polling or streaming finds. Which ones, when, and with
// what words is decided above this layer (aloha::ui::DesktopNotifier); this
// only shows them and reports a click.
//
//   macOS    UNUserNotificationCenter (needs a bundled app — a bare
//            executable has no bundle identifier and gets nothing)
//   Windows  a WinRT toast, for the installed app: Windows knows it by the
//            AUMID on its Start menu shortcut. The tray balloon otherwise.
//   Linux    org.freedesktop.Notifications over D-Bus; the tray where no
//            notification daemon answers.
//   any      the null implementation: nothing is shown, and Settings says why.

#include <QList>
#include <QObject>
#include <QString>

#include <functional>
#include <memory>

namespace aloha::platform {

class TrayService;

/// A button on a notification: Reply, Like, Boost, Mark as read. Which ones a
/// notification carries is decided above; a system without buttons shows none
/// and loses nothing, because every one of them is in the app too.
///
/// What an implementation does with them:
///  - one button per action, in this order, titled `title`;
///  - for `textInput`, a field to type into, with `placeholder` in it and
///    `sendTitle` on its button. Where the system has none, leave it out of
///    the notification or send it back with an empty text: the app then opens
///    the thread;
///  - a press comes back as actionTriggered(id, payload, text), also when the
///    press is what started the app. It must not bring the window forward,
///    and it is not an activated().
///
///   macOS    UNNotificationAction, UNTextInputNotificationAction
///   Linux    the actions of Notify; "inline-reply" where it is advertised
///   Windows  a toast's <actions>: <input type="text"> with a reply button
///            (hint-inputId) and buttons with activationType "background" or
///            "foreground"; arguments carry id and payload. Not written yet.
struct NotificationAction {
    QString id;
    QString title;
    bool textInput = false;
    QString placeholder;
    QString sendTitle;

    bool operator==(const NotificationAction&) const = default;
};

struct DesktopNotification {
    /// Identifies it to the system: posting again with the same key replaces
    /// the one shown (a group that grew), and withdraw() removes it.
    QString key;
    QString title;
    QString body;
    /// The account's handle, when more than one account is signed in.
    QString subtitle;
    /// Notifications that share it are grouped where the system groups
    /// (macOS thread identifier). The post's id, or the notification's.
    QString threadId;
    /// Where a click goes, as the layer above spells it ("status:123",
    /// "profile:45", "activities"). Opaque here; handed back by activated().
    QString target;
    /// Mentions and follow requests interrupt; likes, boosts and follows do
    /// not (macOS interruption level, Linux urgency, a sound or none).
    bool urgent = false;
    /// The buttons, most useful first. Empty: none.
    QList<NotificationAction> actions;
    /// What the actions need to know, as the layer above spells it. Opaque
    /// here; handed back by actionTriggered().
    QString payload;
};

class NotificationService : public QObject {
    Q_OBJECT

public:
    using QObject::QObject;
    ~NotificationService() override;

    /// Whether a posted notification can reach the person at all.
    [[nodiscard]] virtual bool available() const = 0;
    /// Why not, in a sentence for Settings; empty when available.
    [[nodiscard]] virtual QString unavailableReason() const = 0;
    virtual void post(const DesktopNotification&) = 0;
    virtual void withdraw(const QString& key) = 0;
    /// Every set of actions a notification can carry, once at start. macOS
    /// wants them registered before one is shown, and before the press that
    /// started the app is handed over; the others need nothing.
    virtual void prepare(const QList<QList<NotificationAction>>& actionSets)
    {
        Q_UNUSED(actionSets)
    }

    /// The implementation for this platform. `tray` is the fallback where
    /// the native route is missing; it may be null.
    [[nodiscard]] static std::unique_ptr<NotificationService> create(TrayService* tray);

Q_SIGNALS:
    /// The person clicked a notification: its target.
    void activated(const QString& target);
    /// The person pressed one of its buttons. `text` is what they typed, for
    /// an action with a text field.
    void actionTriggered(const QString& actionId, const QString& payload, const QString& text);
    void availabilityChanged();
};

/// Shows nothing. Where nothing else exists, and in tests that do not care.
class NullNotificationService : public NotificationService {
    Q_OBJECT
public:
    explicit NullNotificationService(QString reason, QObject* parent = nullptr);
    [[nodiscard]] bool available() const override { return false; }
    [[nodiscard]] QString unavailableReason() const override { return reason_; }
    void post(const DesktopNotification&) override {}
    void withdraw(const QString&) override {}

private:
    QString reason_;
};

/// QSystemTrayIcon::showMessage: one message at a time, no grouping, no
/// actions. A click reports the target of the message shown last.
class TrayNotificationService : public NotificationService {
    Q_OBJECT
public:
    explicit TrayNotificationService(TrayService* tray, QObject* parent = nullptr);
    [[nodiscard]] bool available() const override;
    [[nodiscard]] QString unavailableReason() const override;
    void post(const DesktopNotification&) override;
    void withdraw(const QString& key) override;

private:
    TrayService* tray_ = nullptr;
    QString lastKey_;
    QString lastTarget_;
};

}  // namespace aloha::platform

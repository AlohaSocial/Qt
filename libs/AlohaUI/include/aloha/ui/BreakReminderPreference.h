// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 05 §10 / §12 — the break reminder's length, which is each person's own
// choice (wellbeing contract, revision 2), per account.
//
// Where it lives depends on the server:
//
//  - **Aloha Social** publishes it as `wellbeing:break_reminder_minutes` in
//    /api/v1/preferences and serves /api/v1/social/break_reminder. There the
//    server holds it, so it is the same on every device: read on account
//    change and when Settings opens, written with a PATCH. A change shows at
//    once and is put back, with a short message, if the server refuses it.
//  - **Any other server** has neither, and the choice stays on this device,
//    per account, in QSettings.
//
// Either way the last known value is kept in QSettings, so the clock has the
// right limit from launch rather than after a round trip. Never chosen
// anywhere means 30 minutes; 0 means off.

#include <QObject>
#include <QString>
#include <QVariantList>

#include <memory>

class QSettings;

namespace aloha::network {
class ApiClient;
}

namespace aloha::ui {

class BreakReminderPreference : public QObject {
    Q_OBJECT

    /// The limit in minutes; 0 = off.
    Q_PROPERTY(int minutes READ minutes NOTIFY minutesChanged)
    /// What the Settings choice offers, as {label, minutes}: the presets,
    /// plus the current value as its own "N minutes" entry when it is not
    /// one of them — a value set elsewhere is shown, not snapped.
    Q_PROPERTY(QVariantList choices READ choices NOTIFY minutesChanged)
    Q_PROPERTY(int currentIndex READ currentIndex NOTIFY minutesChanged)
    /// True when the server holds the value (Aloha Social).
    Q_PROPERTY(bool storedOnServer READ storedOnServer NOTIFY storageChanged)
    Q_PROPERTY(bool saving READ saving NOTIFY savingChanged)
    /// Set when the server refused a change and it was put back; cleared on
    /// the next change.
    Q_PROPERTY(QString errorText READ errorText NOTIFY errorChanged)

public:
    enum class Storage { Unknown, Server, Device };

    static constexpr int kDefaultMinutes = 30;
    static constexpr int kMaxMinutes = 1440;

    /// `store` is not owned and must outlive this; null means the
    /// application's QSettings.
    explicit BreakReminderPreference(QSettings* store = nullptr,
                                     QObject* parent = nullptr);
    ~BreakReminderPreference() override;

    /// Switches to an account: its last known value at once, then the
    /// server's. `client` is null when nobody is signed in, which keeps
    /// everything on the device.
    void setAccount(const QString& accountId, network::ApiClient* client);

    [[nodiscard]] int minutes() const { return minutes_; }
    [[nodiscard]] QVariantList choices() const;
    [[nodiscard]] int currentIndex() const;
    [[nodiscard]] Storage storage() const { return storage_; }
    [[nodiscard]] bool storedOnServer() const { return storage_ == Storage::Server; }
    [[nodiscard]] bool saving() const { return pendingWrites_ > 0; }
    [[nodiscard]] QString errorText() const { return errorText_; }

    /// The person's choice, from Settings. 0…1440; anything else is ignored.
    Q_INVOKABLE void setMinutes(int minutes);
    /// Re-reads the server's value. Called on account change and when the
    /// Settings window opens, so a change made on another device shows up.
    Q_INVOKABLE void refresh();

    /// Off, 15 min, 30 min, 45 min, 1 h, 1.5 h, 2 h — in that order.
    [[nodiscard]] static QList<int> presetMinutes();

Q_SIGNALS:
    void minutesChanged();
    void storageChanged();
    void savingChanged();
    void errorChanged();

private:
    void probeRoute();
    void adoptServerValue(int minutes);
    void showMinutes(int minutes);
    void setStorage(Storage);
    void setError(const QString&);
    void setPendingWrites(int);
    void persist();
    [[nodiscard]] QString key(const QString& name) const;
    [[nodiscard]] static QString labelFor(int minutes);

    std::unique_ptr<QSettings> ownedStore_;
    QSettings* store_ = nullptr;
    network::ApiClient* client_ = nullptr;
    QString accountId_;

    /// What is shown and handed to the clock — optimistic during a write.
    int minutes_ = kDefaultMinutes;
    /// The last value known to stick: confirmed by the server, or stored on
    /// the device. A refused write goes back to this.
    int confirmed_ = kDefaultMinutes;
    Storage storage_ = Storage::Unknown;
    QString errorText_;
    int pendingWrites_ = 0;
    /// Bumped on every account change, so a reply for the previous account
    /// is recognised and dropped.
    int accountGeneration_ = 0;
    /// Bumped on every write, so only the newest one decides what shows.
    int writeGeneration_ = 0;
};

}  // namespace aloha::ui

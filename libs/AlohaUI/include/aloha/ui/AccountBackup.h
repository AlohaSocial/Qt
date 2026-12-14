// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// The account's backup into its own Nextcloud Files (social#3247), as the
// Apple and Android apps show it: GET/PATCH /api/v1/social/backup and
// POST /api/v1/social/backup/run. The server does the work; the app shows the
// state and changes the two things a person chooses — whether it runs, and
// how often. A server without it answers 404 and `available` stays false.

#include <QDateTime>
#include <QJsonObject>
#include <QObject>
#include <QTimer>

namespace aloha::network {
class ApiClient;
}

namespace aloha::ui {

struct BackupState {
    bool enabled = false;
    QString frequency = QStringLiteral("daily");   // daily | weekly
    QString folder;
    int keep = 0;
    QDateTime lastBackupAt;
    QDateTime nextBackupAt;
    QString lastError;
    bool running = false;

    /// Field by field, each with its default: one value this build cannot
    /// read costs that value, not the screen. Nothing when it is not an
    /// object carrying `enabled`.
    static std::optional<BackupState> fromJson(const QJsonObject&);
};

class AccountBackup : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(bool enabled READ enabled NOTIFY changed)
    Q_PROPERTY(QString frequency READ frequency NOTIFY changed)
    Q_PROPERTY(QString folder READ folder NOTIFY changed)
    Q_PROPERTY(int keep READ keep NOTIFY changed)
    Q_PROPERTY(QDateTime lastBackupAt READ lastBackupAt NOTIFY changed)
    Q_PROPERTY(QDateTime nextBackupAt READ nextBackupAt NOTIFY changed)
    Q_PROPERTY(QString lastError READ lastError NOTIFY changed)
    Q_PROPERTY(bool running READ running NOTIFY changed)
    Q_PROPERTY(bool saving READ saving NOTIFY changed)
public:
    explicit AccountBackup(QObject* parent = nullptr);

    /// The account's client, or nullptr when there is no account whose
    /// server could have backups (signed out, not Nextcloud Social).
    void setClient(network::ApiClient* client);

    [[nodiscard]] bool available() const { return state_.has_value(); }
    [[nodiscard]] bool enabled() const { return state_ && state_->enabled; }
    [[nodiscard]] QString frequency() const { return state_ ? state_->frequency : QString(); }
    [[nodiscard]] QString folder() const { return state_ ? state_->folder : QString(); }
    [[nodiscard]] int keep() const { return state_ ? state_->keep : 0; }
    [[nodiscard]] QDateTime lastBackupAt() const { return state_ ? state_->lastBackupAt : QDateTime(); }
    [[nodiscard]] QDateTime nextBackupAt() const { return state_ ? state_->nextBackupAt : QDateTime(); }
    [[nodiscard]] QString lastError() const { return state_ ? state_->lastError : QString(); }
    [[nodiscard]] bool running() const { return state_ && state_->running; }
    [[nodiscard]] bool saving() const { return saving_; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void setEnabled(bool on);
    /// "daily" or "weekly"; anything else is not sent.
    Q_INVOKABLE void setFrequency(const QString& frequency);
    Q_INVOKABLE void runNow();

Q_SIGNALS:
    void changed();
    void failed(const QString& message);

private:
    void change(const QJsonObject& body);
    void adopt(const QJsonObject& answer);

    network::ApiClient* client_ = nullptr;
    std::optional<BackupState> state_;
    bool saving_ = false;
    int generation_ = 0;
    /// While a backup is written, asked again every five seconds.
    QTimer poll_;
};

}  // namespace aloha::ui

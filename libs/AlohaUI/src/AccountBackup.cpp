// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/AccountBackup.h"

#include "aloha/network/ApiClient.h"

#include <QJsonDocument>

namespace aloha::ui {
namespace {

QDateTime readTime(const QJsonValue& v)
{
    const QDateTime t = QDateTime::fromString(v.toString(), Qt::ISODateWithMs);
    return t.isValid() ? t : QDateTime::fromString(v.toString(), Qt::ISODate);
}

network::Endpoint endpoint(network::Endpoint::Method method, const QString& path)
{
    network::Endpoint e;
    e.method = method;
    e.path = path;
    return e;
}

}  // namespace

std::optional<BackupState> BackupState::fromJson(const QJsonObject& o)
{
    if (!o.value(u"enabled").isBool()) {
        return std::nullopt;
    }
    BackupState s;
    s.enabled = o.value(u"enabled").toBool();
    const QString frequency = o.value(u"frequency").toString();
    if (frequency == QLatin1String("daily") || frequency == QLatin1String("weekly")) {
        s.frequency = frequency;
    }
    s.folder = o.value(u"folder").toString();
    s.keep = std::max(0, o.value(u"keep").toInt());
    s.lastBackupAt = readTime(o.value(u"last_backup_at"));
    s.nextBackupAt = readTime(o.value(u"next_backup_at"));
    s.lastError = o.value(u"last_error").toString().trimmed();
    s.running = o.value(u"running").toBool();
    return s;
}

AccountBackup::AccountBackup(QObject* parent) : QObject(parent)
{
    poll_.setInterval(5000);
    connect(&poll_, &QTimer::timeout, this, &AccountBackup::refresh);
}

void AccountBackup::setClient(network::ApiClient* client)
{
    client_ = client;
    ++generation_;
    poll_.stop();
    const bool had = state_.has_value();
    state_.reset();
    saving_ = false;
    if (had) {
        Q_EMIT changed();
    }
    refresh();
}

void AccountBackup::refresh()
{
    if (client_ == nullptr) {
        return;
    }
    const int generation = generation_;
    client_->send(endpoint(network::Endpoint::Method::Get, QStringLiteral("api/v1/social/backup")))
        .then(this, [this, generation](const network::Result<network::Response>& r) {
            if (generation != generation_) {
                return;   // another account since
            }
            if (!r) {
                // 404: this server has no backups; the section stays away.
                if (state_ && r.error().httpStatus == 404) {
                    state_.reset();
                    poll_.stop();
                    Q_EMIT changed();
                }
                return;
            }
            adopt(r->object());
        });
}

void AccountBackup::adopt(const QJsonObject& answer)
{
    const auto state = BackupState::fromJson(answer);
    if (!state) {
        return;
    }
    state_ = state;
    if (state_->running) {
        if (!poll_.isActive()) {
            poll_.start();
        }
    } else {
        poll_.stop();
    }
    Q_EMIT changed();
}

void AccountBackup::setEnabled(bool on)
{
    if (state_ && state_->enabled != on) {
        change(QJsonObject{{QStringLiteral("enabled"), on}});
    }
}

void AccountBackup::setFrequency(const QString& frequency)
{
    if (state_ && state_->frequency != frequency
        && (frequency == QLatin1String("daily") || frequency == QLatin1String("weekly"))) {
        change(QJsonObject{{QStringLiteral("frequency"), frequency}});
    }
}

void AccountBackup::change(const QJsonObject& body)
{
    if (client_ == nullptr) {
        return;
    }
    saving_ = true;
    Q_EMIT changed();
    const int generation = generation_;
    client_->send(endpoint(network::Endpoint::Method::Patch, QStringLiteral("api/v1/social/backup")).withJsonBody(body))
        .then(this, [this, generation](const network::Result<network::Response>& r) {
            if (generation != generation_) {
                return;
            }
            saving_ = false;
            if (r) {
                adopt(r->object());
            } else {
                Q_EMIT failed(r.error().serverMessage.isEmpty() ? r.error().toString() : r.error().serverMessage);
                Q_EMIT changed();
                refresh();   // back to what the server has
            }
        });
}

void AccountBackup::runNow()
{
    if (client_ == nullptr || running()) {
        return;
    }
    const int generation = generation_;
    client_->send(endpoint(network::Endpoint::Method::Post, QStringLiteral("api/v1/social/backup/run")).withJsonBody({}))
        .then(this, [this, generation](const network::Result<network::Response>& r) {
            if (generation != generation_) {
                return;
            }
            if (r) {
                adopt(r->object());
            } else {
                Q_EMIT failed(r.error().serverMessage.isEmpty() ? r.error().toString() : r.error().serverMessage);
            }
        });
}

}  // namespace aloha::ui

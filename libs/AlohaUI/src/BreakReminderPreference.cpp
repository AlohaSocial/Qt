// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/BreakReminderPreference.h"

#include "aloha/models/Preferences.h"
#include "aloha/network/ApiClient.h"
#include "aloha/network/Endpoint.h"

#include <QSettings>
#include <QVariantMap>

#include <algorithm>

namespace aloha::ui {

using network::Endpoint;

namespace {

const auto kServer = QStringLiteral("server");
const auto kDevice = QStringLiteral("device");

}  // namespace

BreakReminderPreference::BreakReminderPreference(QSettings* store, QObject* parent)
    : QObject(parent), store_(store)
{
    if (store_ == nullptr) {
        ownedStore_ = std::make_unique<QSettings>();
        store_ = ownedStore_.get();
    }
}

BreakReminderPreference::~BreakReminderPreference() = default;

QList<int> BreakReminderPreference::presetMinutes()
{
    return {0, 15, 30, 45, 60, 90, 120};
}

QString BreakReminderPreference::labelFor(int minutes)
{
    switch (minutes) {
    case 0:   return tr("Off");
    case 15:  return tr("15 minutes");
    case 30:  return tr("30 minutes");
    case 45:  return tr("45 minutes");
    case 60:  return tr("1 hour");
    case 90:  return tr("1.5 hours");
    case 120: return tr("2 hours");
    default:
        //: A break-reminder length set elsewhere that is not one of the
        //: offered choices.
        return tr("%n minutes", nullptr, minutes);
    }
}

QVariantList BreakReminderPreference::choices() const
{
    QList<int> values = presetMinutes();
    if (!values.contains(minutes_)) {
        values.insert(std::upper_bound(values.begin(), values.end(), minutes_), minutes_);
    }
    QVariantList out;
    for (const int value : values) {
        out.append(QVariantMap{{QStringLiteral("label"), labelFor(value)},
                               {QStringLiteral("minutes"), value}});
    }
    return out;
}

int BreakReminderPreference::currentIndex() const
{
    QList<int> values = presetMinutes();
    if (!values.contains(minutes_)) {
        values.insert(std::upper_bound(values.begin(), values.end(), minutes_), minutes_);
    }
    return static_cast<int>(values.indexOf(minutes_));
}

QString BreakReminderPreference::key(const QString& name) const
{
    // The same scoping SettingsController uses for per-account choices.
    return QStringLiteral("accounts/%1/breakReminder/%2")
        .arg(accountId_.isEmpty() ? QStringLiteral("default") : accountId_, name);
}

void BreakReminderPreference::setAccount(const QString& accountId,
                                         network::ApiClient* client)
{
    ++accountGeneration_;
    accountId_ = accountId;
    client_ = client;
    setPendingWrites(0);
    setError({});

    const QString remembered = store_->value(key(QStringLiteral("storage"))).toString();
    setStorage(remembered == kServer   ? Storage::Server
               : remembered == kDevice ? Storage::Device
                                       : Storage::Unknown);
    const int stored = store_->value(key(QStringLiteral("minutes")), kDefaultMinutes).toInt();
    confirmed_ = std::clamp(stored, 0, kMaxMinutes);
    showMinutes(confirmed_);
    refresh();
}

void BreakReminderPreference::refresh()
{
    if (client_ == nullptr) {
        return;
    }
    const int generation = accountGeneration_;
    client_->send(Endpoint::instance::preferences())
        .then(this, [this, generation](const network::Result<network::Response>& r) {
            if (generation != accountGeneration_) {
                return;
            }
            if (r) {
                const auto prefs = models::Preferences::fromJson(r->object());
                if (prefs.breakReminderMinutes) {
                    adoptServerValue(*prefs.breakReminderMinutes);
                    return;
                }
            }
            // No key in the preferences — a plain Mastodon, or a failed
            // request. The route itself settles which.
            probeRoute();
        });
}

void BreakReminderPreference::probeRoute()
{
    const int generation = accountGeneration_;
    client_->send(Endpoint::wellbeing::breakReminder())
        .then(this, [this, generation](const network::Result<network::Response>& r) {
            if (generation != accountGeneration_) {
                return;
            }
            if (r) {
                if (const auto minutes = models::readBreakReminderAnswer(r->object())) {
                    adoptServerValue(*minutes);
                    return;
                }
            }
            // A server that does not know the route keeps the choice on the
            // device. A transport failure or a 5xx decides nothing: what was
            // known before stays, so going offline does not move a person's
            // setting off their server.
            const int status = r ? r->status : r.error().httpStatus;
            if (r || status == 404 || status == 405) {
                setStorage(Storage::Device);
                persist();
            }
        });
}

void BreakReminderPreference::adoptServerValue(int minutes)
{
    setStorage(Storage::Server);
    // A write in flight is newer than whatever this read saw.
    if (saving()) {
        return;
    }
    confirmed_ = std::clamp(minutes, 0, kMaxMinutes);
    persist();
    showMinutes(confirmed_);
}

void BreakReminderPreference::setMinutes(int minutes)
{
    if (minutes < 0 || minutes > kMaxMinutes) {
        return;
    }
    setError({});
    if (minutes == minutes_) {
        return;
    }
    if (client_ == nullptr || storage_ == Storage::Device) {
        confirmed_ = minutes;
        persist();
        showMinutes(minutes);
        return;
    }

    // Optimistic: the choice shows, and reaches the clock, before the server
    // has answered.
    showMinutes(minutes);
    setPendingWrites(pendingWrites_ + 1);
    const int generation = accountGeneration_;
    const int write = ++writeGeneration_;
    client_->send(Endpoint::wellbeing::setBreakReminder(minutes))
        .then(this, [this, generation, write, minutes](
                        const network::Result<network::Response>& r) {
            if (generation != accountGeneration_) {
                return;
            }
            setPendingWrites(std::max(pendingWrites_ - 1, 0));
            const bool newest = write == writeGeneration_;
            if (r) {
                setStorage(Storage::Server);
                confirmed_ = std::clamp(
                    models::readBreakReminderAnswer(r->object()).value_or(minutes), 0,
                    kMaxMinutes);
                persist();
                if (newest) {
                    showMinutes(confirmed_);
                }
                return;
            }
            if (storage_ == Storage::Unknown
                && (r.error().httpStatus == 404 || r.error().httpStatus == 405)) {
                // Not an Aloha Social server after all: the choice is the
                // device's to keep, and it stands.
                setStorage(Storage::Device);
                confirmed_ = minutes;
                persist();
                return;
            }
            if (newest) {
                showMinutes(confirmed_);
                setError(tr("Couldn't save the break reminder on your server, "
                            "so it is back to what it was."));
            }
        });
}

void BreakReminderPreference::showMinutes(int minutes)
{
    if (minutes_ == minutes) {
        return;
    }
    minutes_ = minutes;
    Q_EMIT minutesChanged();
}

void BreakReminderPreference::setStorage(Storage storage)
{
    if (storage_ == storage) {
        return;
    }
    storage_ = storage;
    Q_EMIT storageChanged();
}

void BreakReminderPreference::setError(const QString& text)
{
    if (errorText_ == text) {
        return;
    }
    errorText_ = text;
    Q_EMIT errorChanged();
}

void BreakReminderPreference::setPendingWrites(int count)
{
    const bool was = saving();
    pendingWrites_ = count;
    if (was != saving()) {
        Q_EMIT savingChanged();
    }
}

void BreakReminderPreference::persist()
{
    store_->setValue(key(QStringLiteral("minutes")), confirmed_);
    if (storage_ != Storage::Unknown) {
        store_->setValue(key(QStringLiteral("storage")),
                         storage_ == Storage::Server ? kServer : kDevice);
    }
}

}  // namespace aloha::ui

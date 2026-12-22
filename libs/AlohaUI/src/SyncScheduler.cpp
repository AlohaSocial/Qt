// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/SyncScheduler.h"

#include "aloha/platform/PowerState.h"
#include "aloha/ui/MinuteClock.h"

#include <QDateTime>
#include <QGuiApplication>
#include <QNetworkInformation>

namespace aloha::ui {
namespace {

/// How often the clock is looked at. The timer stands still while the
/// computer sleeps; the clock does not.
constexpr int kLookSeconds = 10;
/// A look this late was not merely late.
constexpr int kSleptSeconds = 60;

}  // namespace

SyncScheduler::SyncScheduler(QObject* parent) : QObject(parent)
{
    around_.now = [] { return QDateTime::currentSecsSinceEpoch(); };
    around_.visible = [] { return MinuteClock::anyWindowVisible(); };
    around_.savingPower = [] { return platform::PowerState::saving(); };
    timer_.setInterval(kLookSeconds * 1000);
    connect(&timer_, &QTimer::timeout, this, &SyncScheduler::look);
    if (auto* gui = qobject_cast<QGuiApplication*>(QCoreApplication::instance())) {
        // Back in front after a while in the background, at the background's
        // slower pace: what is there now is shown at once.
        connect(gui, &QGuiApplication::applicationStateChanged, this,
                [this](Qt::ApplicationState state) {
                    if (state == Qt::ApplicationActive) {
                        look();
                    }
                });
    }
}

void SyncScheduler::setSurroundings(Surroundings around)
{
    around_ = std::move(around);
    lastLook_ = lastDue_ = around_.now();
}

void SyncScheduler::start()
{
    running_ = true;
    lastLook_ = lastDue_ = around_.now();
    timer_.start();
    watchNetwork();
}

void SyncScheduler::stop()
{
    running_ = false;
    timer_.stop();
}

void SyncScheduler::setInterval(int seconds)
{
    interval_ = qMax(kLookSeconds, seconds);
}

void SyncScheduler::setStreaming(bool streaming)
{
    streaming_ = streaming;
}

int SyncScheduler::effectiveInterval() const
{
    int seconds = streaming_ ? qMax(interval_, kStreamingInterval) : interval_;
    if (!around_.visible()) {
        seconds *= 2;
    }
    if (around_.savingPower()) {
        seconds *= 2;
    }
    return seconds;
}

void SyncScheduler::look()
{
    if (!running_) {
        return;
    }
    const qint64 now = around_.now();
    const qint64 since = now - lastLook_;
    lastLook_ = now;
    // Asleep, or stopped for so long that it comes to the same. A clock set
    // back only starts the wait anew.
    if (since > kSleptSeconds) {
        lastDue_ = now;
        Q_EMIT resumed();
        return;
    }
    if (now < lastDue_) {
        lastDue_ = now;
    }
    if (now - lastDue_ >= effectiveInterval()) {
        lastDue_ = now;
        Q_EMIT due();
    }
}

void SyncScheduler::watchNetwork()
{
    if (networkWatched_) {
        return;
    }
    networkWatched_ = true;
    // Optional: where no backend knows the network's state, the interval
    // finds out on its own.
    if (!QNetworkInformation::loadBackendByFeatures(QNetworkInformation::Feature::Reachability)) {
        return;
    }
    auto* network = QNetworkInformation::instance();
    wasOffline_ = network->reachability() == QNetworkInformation::Reachability::Disconnected;
    connect(network, &QNetworkInformation::reachabilityChanged, this,
            [this](QNetworkInformation::Reachability reachability) {
                const bool offline = reachability == QNetworkInformation::Reachability::Disconnected;
                const bool back = wasOffline_ && !offline;
                wasOffline_ = offline;
                if (back && running_) {
                    lastLook_ = lastDue_ = around_.now();
                    Q_EMIT resumed();
                }
            });
}

}  // namespace aloha::ui

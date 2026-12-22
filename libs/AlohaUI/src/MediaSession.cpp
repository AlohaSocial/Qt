// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/MediaSession.h"

#include <QSettings>

namespace aloha::ui {

namespace {
const QString kSpeed = QStringLiteral("media/audioSpeed");
}

MediaSession::MediaSession(QObject* parent) : QObject(parent)
{
    // A stored value the menu could not show as chosen is normal speed.
    const double stored = QSettings().value(kSpeed, 1.0).toDouble();
    speed_ = speeds().contains(stored) ? stored : 1.0;
}

QVariantList MediaSession::speeds()
{
    // The steps podcast listeners use; Apple's list.
    return {0.75, 1.0, 1.25, 1.5, 2.0};
}

void MediaSession::setSpeed(double speed)
{
    speed = speeds().contains(speed) ? speed : 1.0;
    if (qFuzzyCompare(speed_, speed)) {
        return;
    }
    speed_ = speed;
    QSettings().setValue(kSpeed, speed);
    Q_EMIT speedChanged();
}

void MediaSession::setService(platform::NowPlayingService* service)
{
    if (service_ != nullptr) {
        disconnect(service_, nullptr, this, nullptr);
    }
    service_ = service;
    if (service_ != nullptr) {
        using S = platform::NowPlayingService;
        connect(service_, &S::playRequested, this, &MediaSession::playRequested);
        connect(service_, &S::pauseRequested, this, &MediaSession::pauseRequested);
        connect(service_, &S::toggleRequested, this, &MediaSession::toggleRequested);
        connect(service_, &S::nextRequested, this, &MediaSession::nextRequested);
        connect(service_, &S::previousRequested, this, &MediaSession::previousRequested);
        connect(service_, &S::stopRequested, this, &MediaSession::stopRequested);
    }
    Q_EMIT serviceChanged();
}

void MediaSession::update(const QString& title, const QString& artist, const QUrl& artwork,
                          double duration, double position, bool playing)
{
    if (service_ != nullptr) {
        service_->update({title, artist, artwork, duration, position, playing, speed_});
    }
}

void MediaSession::clear()
{
    if (service_ != nullptr) {
        service_->clear();
    }
}

}  // namespace aloha::ui

// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/MediaSession.h"

namespace aloha::ui {

MediaSession::MediaSession(QObject* parent) : QObject(parent) {}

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
        service_->update({title, artist, artwork, duration, position, playing});
    }
}

void MediaSession::clear()
{
    if (service_ != nullptr) {
        service_->clear();
    }
}

}  // namespace aloha::ui

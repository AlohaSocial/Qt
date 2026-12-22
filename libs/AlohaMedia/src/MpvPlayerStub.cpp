// SPDX-License-Identifier: GPL-3.0-or-later
// MpvPlayer in a build without libmpv: the properties keep what they are
// given, nothing plays, and the item says why.
#include "aloha/media/MpvPlayer.h"

#include <QPainter>

#include <algorithm>

namespace aloha::media {

bool MpvPlayer::isAvailable()
{
    return false;
}

QList<MediaLibrary> MpvPlayer::libraries()
{
    return {};
}

MpvPlayer::MpvPlayer(QQuickItem* parent) : QQuickPaintedItem(parent) {}

MpvPlayer::~MpvPlayer() = default;

void MpvPlayer::paint(QPainter* painter)
{
    if (source_.isEmpty()) {
        return;
    }
    const QRectF area = boundingRect();
    painter->fillRect(area, Qt::black);
    painter->setPen(QColor(255, 255, 255, 170));
    painter->drawText(area.adjusted(16, 16, -16, -16), Qt::AlignCenter | Qt::TextWordWrap,
                      tr("Video is not available in this build."));
}

void MpvPlayer::setSource(const QUrl& url)
{
    if (source_ == url) {
        return;
    }
    source_ = url;
    Q_EMIT sourceChanged();
    update();
    if (!url.isEmpty()) {
        refuse(audioOnly_ ? tr("Sound is not available in this build.")
                          : tr("Video is not available in this build."));
    }
}

void MpvPlayer::setMuted(bool muted)
{
    if (muted_ != muted) {
        muted_ = muted;
        Q_EMIT mutedChanged();
    }
}

void MpvPlayer::setLoop(bool loop)
{
    if (loop_ != loop) {
        loop_ = loop;
        Q_EMIT loopChanged();
    }
}

void MpvPlayer::setVolume(int volume)
{
    volume = std::clamp(volume, 0, 100);
    if (volume_ != volume) {
        volume_ = volume;
        Q_EMIT volumeChanged();
    }
}

void MpvPlayer::setSpeed(double speed)
{
    speed = std::clamp(speed, 0.25, 3.0);
    if (!qFuzzyCompare(speed_, speed)) {
        speed_ = speed;
        Q_EMIT speedChanged();
    }
}

void MpvPlayer::setAudioOnly(bool on)
{
    if (audioOnly_ != on) {
        audioOnly_ = on;
        Q_EMIT audioOnlyChanged();
    }
}

void MpvPlayer::setLocalFiles(bool on)
{
    if (localFiles_ != on) {
        localFiles_ = on;
        Q_EMIT localFilesChanged();
    }
}

void MpvPlayer::selectTrack(const QString&, int) {}
void MpvPlayer::play() {}
void MpvPlayer::pause() {}
void MpvPlayer::togglePlay() {}
void MpvPlayer::seek(double) {}
void MpvPlayer::stop() {}

}  // namespace aloha::media

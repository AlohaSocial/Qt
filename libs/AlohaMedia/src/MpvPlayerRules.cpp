// SPDX-License-Identifier: GPL-3.0-or-later
// The parts of MpvPlayer that are the same with and without libmpv.
#include "aloha/media/MpvPlayer.h"

namespace aloha::media {

bool MpvPlayer::mayPlay(const QUrl& url, bool localFiles)
{
    const QString scheme = url.scheme().toLower();
    if (scheme == QLatin1String("https") || scheme == QLatin1String("http")) {
        return !url.host().isEmpty();
    }
    return localFiles && url.isLocalFile();
}

void MpvPlayer::refuse(const QString& message)
{
    // Later, so a handler set beside `source` in the same QML object is
    // already connected.
    QMetaObject::invokeMethod(this, [this, message] { Q_EMIT errorOccurred(message); },
                              Qt::QueuedConnection);
}

}  // namespace aloha::media

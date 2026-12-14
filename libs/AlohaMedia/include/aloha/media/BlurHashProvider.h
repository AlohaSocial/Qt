// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 05 §4 — the blurhash placeholder is painted immediately and there is no
// layout shift when the real image arrives. Served to QML as
// image://aloha-blurhash/<hash>?w=..&h=..

#include <QQuickImageProvider>

namespace aloha::media {

class BlurHashProvider : public QQuickImageProvider {
public:
    static constexpr auto kId = "aloha-blurhash";

    BlurHashProvider();

    QImage requestImage(const QString& id, QSize* size,
                        const QSize& requestedSize) override;
};

}  // namespace aloha::media

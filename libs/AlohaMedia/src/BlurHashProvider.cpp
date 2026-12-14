// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/media/BlurHashProvider.h"

#include "aloha/media/BlurHash.h"

#include <QUrlQuery>

namespace aloha::media {

BlurHashProvider::BlurHashProvider()
    : QQuickImageProvider(QQuickImageProvider::Image)
{
}

QImage BlurHashProvider::requestImage(const QString& id, QSize* size,
                                      const QSize& requestedSize)
{
    // A blurhash is a handful of coefficients, so it is decoded small and
    // scaled up by the scene graph — decoding at the displayed size would be
    // a great deal of arithmetic for an image that is deliberately blurry.
    constexpr int kDecodeWidth = 32;

    const QString hash = QUrl::fromPercentEncoding(id.section(u'?', 0, 0).toUtf8());
    double aspect = 1.0;
    if (const QString query = id.section(u'?', 1); !query.isEmpty()) {
        const QUrlQuery items{query};
        const double w = items.queryItemValue(QStringLiteral("w")).toDouble();
        const double h = items.queryItemValue(QStringLiteral("h")).toDouble();
        if (w > 0.0 && h > 0.0) {
            aspect = w / h;
        }
    }
    const int height = std::max(1, static_cast<int>(kDecodeWidth / aspect));

    QImage image = BlurHash::decode(hash, kDecodeWidth, height);
    if (image.isNull()) {
        // An invalid hash is a cosmetic loss, never a missing row: a flat
        // neutral tile stands in and the layout is unchanged.
        image = QImage(kDecodeWidth, height, QImage::Format_RGB32);
        image.fill(QColor(128, 122, 118));
    }
    if (size != nullptr) {
        *size = image.size();
    }
    if (requestedSize.isValid() && !requestedSize.isEmpty()) {
        return image.scaled(requestedSize, Qt::IgnoreAspectRatio,
                            Qt::SmoothTransformation);
    }
    return image;
}

}  // namespace aloha::media

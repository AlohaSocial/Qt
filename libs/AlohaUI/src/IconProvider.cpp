// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/IconProvider.h"

#include "aloha/platform/Icons.h"

#include <algorithm>

#include <QColor>
#include <QFont>
#include <QPainter>

namespace aloha::ui {
namespace {

/// The icon's text glyph as a picture. An icon theme may lack a name, and a
/// plain window manager may have no theme at all: a button is never empty.
QImage glyphPicture(const QString& glyph, int pixels)
{
    QImage image(pixels, pixels, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    QFont font = painter.font();
    font.setPixelSize(std::max(1, pixels * 9 / 10));
    painter.setFont(font);
    painter.setPen(Qt::black);
    painter.drawText(image.rect(), Qt::AlignCenter | Qt::TextDontClip, glyph);
    return image;
}

}  // namespace

IconProvider::IconProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}

QImage IconProvider::requestImage(const QString& id, QSize* size, const QSize& requestedSize)
{
    // "<name>/<#rrggbb>" — the colour is part of the id so Qt's cache keeps
    // one image per tint.
    const QString name = id.section(u'/', 0, 0);
    const QColor colour(QLatin1Char('#') + id.section(u'/', 1, 1));
    const platform::IconSpec* spec = platform::iconSpec(name);
    const int pixels = std::max({requestedSize.width(), requestedSize.height(), 16});
    QImage image = spec != nullptr ? platform::IconRenderer::instance().render(*spec, pixels)
                                   : QImage();
    if (image.isNull() && spec != nullptr) {
        image = glyphPicture(spec->glyph, pixels);
    }
    if (!image.isNull()) {
        QPainter painter(&image);
        painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
        painter.fillRect(image.rect(), colour.isValid() ? colour : QColor(Qt::black));
    }
    if (size != nullptr) {
        *size = image.size();
    }
    return image;
}

}  // namespace aloha::ui

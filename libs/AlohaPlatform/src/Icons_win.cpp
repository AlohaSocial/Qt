// SPDX-License-Identifier: GPL-3.0-or-later
// 05 §3 — Segoe Fluent Icons (Windows 11), Segoe MDL2 Assets before it.
#include "aloha/platform/Icons.h"

#include <QFont>
#include <QFontDatabase>
#include <QPainter>

namespace aloha::platform {
namespace {

class WindowsIcons final : public IconRenderer {
public:
    [[nodiscard]] QImage render(const IconSpec& spec, int pixels) const override
    {
        if (spec.fluent == 0 || pixels <= 0) {
            return {};
        }
        static const QString family = [] {
            for (const char* name : {"Segoe Fluent Icons", "Segoe MDL2 Assets"}) {
                if (QFontDatabase::hasFamily(QString::fromLatin1(name))) {
                    return QString::fromLatin1(name);
                }
            }
            return QString();
        }();
        if (family.isEmpty()) {
            return {};
        }
        QImage out(pixels, pixels, QImage::Format_ARGB32_Premultiplied);
        out.fill(Qt::transparent);
        QPainter painter(&out);
        painter.setRenderHint(QPainter::TextAntialiasing);
        QFont font(family);
        font.setPixelSize(pixels);
        painter.setFont(font);
        painter.setPen(Qt::black);
        painter.drawText(out.rect(), Qt::AlignCenter, QString(QChar(spec.fluent)));
        return out;
    }
};

}  // namespace

const IconRenderer& IconRenderer::instance()
{
    static WindowsIcons icons;
    return icons;
}

}  // namespace aloha::platform

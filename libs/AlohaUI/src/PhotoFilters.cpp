// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/PhotoFilters.h"

#include <algorithm>
#include <cmath>

namespace aloha::ui {
namespace {

int clamp255(double v)
{
    return static_cast<int>(std::lround(std::clamp(v, 0.0, 255.0)));
}

double luma(double r, double g, double b)
{
    return 0.2126 * r + 0.7152 * g + 0.0722 * b;
}

}  // namespace

QStringList photoFilterNames()
{
    return {QStringLiteral("original"), QStringLiteral("mono"), QStringLiteral("noir"),
            QStringLiteral("warm"),     QStringLiteral("cool"), QStringLiteral("vivid"),
            QStringLiteral("faded"),    QStringLiteral("sepia")};
}

QImage applyPhotoFilter(const QImage& source, const QString& name)
{
    if (name == QLatin1String("original") || !photoFilterNames().contains(name) || source.isNull()) {
        return source;
    }
    QImage image = source.convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < image.height(); ++y) {
        auto* line = reinterpret_cast<QRgb*>(image.scanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            const QRgb px = line[x];
            double r = qRed(px);
            double g = qGreen(px);
            double b = qBlue(px);
            const double l = luma(r, g, b);
            if (name == QLatin1String("mono")) {
                r = g = b = l;
            } else if (name == QLatin1String("noir")) {
                const double v = (l - 128.0) * 1.4 + 118.0;   // more contrast, a little darker
                r = g = b = v;
            } else if (name == QLatin1String("warm")) {
                r = r * 1.08 + 8;
                g = g * 1.02 + 2;
                b = b * 0.88;
            } else if (name == QLatin1String("cool")) {
                r = r * 0.9;
                g = g * 1.01;
                b = b * 1.08 + 10;
            } else if (name == QLatin1String("vivid")) {
                const double s = 1.35;
                r = l + (r - l) * s;
                g = l + (g - l) * s;
                b = l + (b - l) * s;
                r = (r - 128.0) * 1.08 + 128.0;
                g = (g - 128.0) * 1.08 + 128.0;
                b = (b - 128.0) * 1.08 + 128.0;
            } else if (name == QLatin1String("faded")) {
                const double s = 0.7;
                r = (l + (r - l) * s) * 0.82 + 34;
                g = (l + (g - l) * s) * 0.82 + 34;
                b = (l + (b - l) * s) * 0.82 + 38;
            } else if (name == QLatin1String("sepia")) {
                const double nr = 0.393 * r + 0.769 * g + 0.189 * b;
                const double ng = 0.349 * r + 0.686 * g + 0.168 * b;
                const double nb = 0.272 * r + 0.534 * g + 0.131 * b;
                r = nr;
                g = ng;
                b = nb;
            }
            line[x] = qRgba(clamp255(r), clamp255(g), clamp255(b), qAlpha(px));
        }
    }
    return image;
}

}  // namespace aloha::ui

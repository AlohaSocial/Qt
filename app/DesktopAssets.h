// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "aloha/platform/Icons.h"

#include <QApplication>
#include <QFontDatabase>
#include <QFontInfo>
#include <QIcon>
#include <QImageReader>

namespace aloha::app {

inline void configurePackagedIconFallback()
{
    // The strict snap may not have the host's icon theme connected. Prefer the
    // system theme when it is available, then use the packaged Adwaita theme
    // before ever falling back to a text glyph. Other distributions keep their
    // existing platform-selected icon themes and fallback behavior.
    if (!qEnvironmentVariableIsEmpty("SNAP")) {
        QIcon::setFallbackThemeName(QStringLiteral("Adwaita"));
    }
}

// The installed package smoke test calls the real renderer and font database,
// rather than passing on a fallback glyph or an empty-but-valid screenshot.
[[nodiscard]] inline bool checkDesktopAssets()
{
    bool assetsOk = QImageReader::supportedImageFormats().contains(QByteArrayLiteral("svg"));
    // Bypass IconProvider's text-glyph fallback: the actual native icon
    // renderer must produce nontransparent pixels for these media icons.
    for (const char* name : {"videos", "shorts", "play", "pause", "volume",
                             "volume-off", "fullscreen", "home", "settings"}) {
        const auto* spec = aloha::platform::iconSpec(QString::fromLatin1(name));
        const QImage image = spec != nullptr
            ? aloha::platform::IconRenderer::instance().render(*spec, 32) : QImage();
        bool drawn = false;
        for (int y = 0; y < image.height() && !drawn; ++y) {
            for (int x = 0; x < image.width() && !drawn; ++x) {
                drawn = image.pixelColor(x, y).alpha() > 0;
            }
        }
        qInfo("Desktop asset %s: %s", name, drawn ? "rendered" : "missing");
        assetsOk = assetsOk && drawn;
    }
    const QString sansFamily = QFontInfo(QFont(QStringLiteral("sans-serif"))).family();
    const QString defaultFamily = QFontInfo(QApplication::font()).family();
    qInfo("Desktop fonts: default=%s, sans-serif=%s", qPrintable(defaultFamily),
          qPrintable(sansFamily));
    const auto isSerif = [](const QString& family) {
        return family.contains(QLatin1String("serif"), Qt::CaseInsensitive)
            && !family.contains(QLatin1String("sans"), Qt::CaseInsensitive);
    };
    assetsOk = assetsOk && QFontDatabase::hasFamily(QStringLiteral("DejaVu Sans"))
        && !sansFamily.isEmpty() && !isSerif(sansFamily)
        && !defaultFamily.isEmpty() && !isSerif(defaultFamily);
    return assetsOk;
}

} // namespace aloha::app

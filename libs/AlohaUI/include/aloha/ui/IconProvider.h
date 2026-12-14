// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 05 §3 — image://icon/<name>/<colour>: the platform's icon for a semantic
// name, tinted by painting (not by a shader, so Qt's software renderer
// shows it too). An unknown name or a platform without a picture gives a
// null image; Icon.qml then draws the icon's text glyph.

#include <QQuickImageProvider>

namespace aloha::ui {

class IconProvider : public QQuickImageProvider {
public:
    static constexpr const char* kId = "icon";
    IconProvider();
    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;
};

}  // namespace aloha::ui

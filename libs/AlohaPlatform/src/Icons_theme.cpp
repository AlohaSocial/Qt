// SPDX-License-Identifier: GPL-3.0-or-later
// 05 §3 — the desktop's icon theme (Adwaita on GNOME, Breeze on Plasma,
// whatever the person chose), through Qt's freedesktop lookup.
#include "aloha/platform/Icons.h"

#include <QIcon>

namespace aloha::platform {
namespace {

class ThemeIcons final : public IconRenderer {
public:
    [[nodiscard]] QImage render(const IconSpec& spec, int pixels) const override
    {
        if (pixels <= 0) {
            return {};
        }
        for (const QString& name : spec.themeNames) {
            if (!QIcon::hasThemeIcon(name)) {
                continue;
            }
            const QIcon icon = QIcon::fromTheme(name);
            const QImage image = icon.pixmap(QSize(pixels, pixels)).toImage();
            if (!image.isNull()) {
                return toTemplate(image.scaled(pixels, pixels, Qt::KeepAspectRatio,
                                               Qt::SmoothTransformation));
            }
        }
        return {};
    }
};

}  // namespace

const IconRenderer& IconRenderer::instance()
{
    static ThemeIcons icons;
    return icons;
}

}  // namespace aloha::platform

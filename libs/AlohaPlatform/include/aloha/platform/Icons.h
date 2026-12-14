// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 05 §3 — icons are the platform's own: SF Symbols on macOS, Segoe Fluent
// Icons on Windows 11, the desktop's icon theme (Adwaita, Breeze, …) on
// Linux. The content layer names an icon by meaning ("reply", "boost");
// this table says what each platform calls it. The renderer draws a black
// template the caller tints; where nothing can be drawn it returns a null
// image and the QML shows the icon's text glyph instead.

#include <QImage>
#include <QList>
#include <QString>
#include <QStringList>

namespace aloha::platform {

struct IconSpec {
    QString name;
    /// SF Symbol name (macOS 13+).
    QString sfSymbol;
    /// Segoe Fluent Icons codepoint, verified against Microsoft's table.
    char16_t fluent = 0;
    /// freedesktop / Adwaita / Breeze names, best first.
    QStringList themeNames;
    /// The text glyph the app drew before, and draws when nothing else can.
    QString glyph;
};

/// Every icon the app uses, by semantic name.
[[nodiscard]] const QList<IconSpec>& iconTable();
/// The spec for a name, or nullptr.
[[nodiscard]] const IconSpec* iconSpec(const QString& name);

class IconRenderer {
public:
    virtual ~IconRenderer() = default;
    /// A black-on-transparent template, `pixels` square; null when the
    /// platform has no picture for it.
    [[nodiscard]] virtual QImage render(const IconSpec&, int pixels) const = 0;
    /// The platform's renderer.
    [[nodiscard]] static const IconRenderer& instance();
};

/// Reduces any image to a black template with the same alpha.
[[nodiscard]] QImage toTemplate(const QImage&);

}  // namespace aloha::platform

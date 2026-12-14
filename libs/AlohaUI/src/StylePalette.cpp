// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/StylePalette.h"

#include "aloha/design/DesignTokens.h"

#include <QGuiApplication>

namespace aloha::ui {

QPalette paletteFor(const design::Palette& p, bool dark)
{
    using design::mix;
    QPalette out;
    // White on the accent, as GNOME, Plasma, Windows and macOS all draw it,
    // unless the accent is so light that white stops being readable (a
    // yellow accent): then black.
    const QColor onAccent = design::contrastRatio(QColor(Qt::white), p.accent) >= 3.0
                                ? QColor(Qt::white)
                                : QColor(Qt::black);
    const auto set = [&out](QPalette::ColorGroup group, QPalette::ColorRole role,
                            const QColor& colour) { out.setColor(group, role, colour); };
    for (const auto group : {QPalette::Active, QPalette::Inactive}) {
        set(group, QPalette::Window, p.sidebarFill);
        set(group, QPalette::WindowText, p.label);
        set(group, QPalette::Base, p.background);
        set(group, QPalette::AlternateBase, p.surfaceRaised);
        set(group, QPalette::Text, p.label);
        set(group, QPalette::PlaceholderText, p.tertiaryLabel);
        set(group, QPalette::Button, p.surfaceRaised);
        set(group, QPalette::ButtonText, p.label);
        set(group, QPalette::BrightText, dark ? QColor(Qt::black) : QColor(Qt::white));
        set(group, QPalette::Highlight, p.accent);
        set(group, QPalette::HighlightedText, onAccent);
        set(group, QPalette::Accent, p.accent);
        set(group, QPalette::Link, p.accent);
        set(group, QPalette::LinkVisited, mix(p.accent, p.label, 0.75));
        set(group, QPalette::Light, mix(p.surfaceRaised, QColor(Qt::white), 0.5));
        set(group, QPalette::Midlight, mix(p.surfaceRaised, p.separator, 0.5));
        set(group, QPalette::Mid, p.separator);
        // Basic draws unselected tabs and pressed buttons in Dark; a step
        // past the separator, not towards the text, keeps them in the
        // window's register.
        set(group, QPalette::Dark, mix(p.separator, p.surfaceRaised, 0.6));
        set(group, QPalette::Shadow, QColor(0, 0, 0, dark ? 160 : 70));
        set(group, QPalette::ToolTipBase, dark ? QColor(QStringLiteral("#f2f2f2"))
                                               : QColor(QStringLiteral("#2b2b2f")));
        set(group, QPalette::ToolTipText, dark ? QColor(QStringLiteral("#1b1b1b"))
                                               : QColor(QStringLiteral("#ffffff")));
    }
    // Disabled: the same grounds, text at half strength, as libadwaita and
    // Breeze dim a disabled control.
    for (int role = 0; role < QPalette::NColorRoles; ++role) {
        const auto r = static_cast<QPalette::ColorRole>(role);
        out.setColor(QPalette::Disabled, r, out.color(QPalette::Active, r));
    }
    for (const auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText,
                            QPalette::PlaceholderText, QPalette::HighlightedText}) {
        out.setColor(QPalette::Disabled, role,
                     mix(out.color(QPalette::Active, role), p.background, 0.5));
    }
    out.setColor(QPalette::Disabled, QPalette::Highlight, mix(p.accent, p.background, 0.5));
    out.setColor(QPalette::Disabled, QPalette::Accent, mix(p.accent, p.background, 0.5));
    return out;
}

void followTokens(design::DesignTokens* tokens, const QString& quickStyle)
{
    if (tokens == nullptr
        || (quickStyle != QLatin1String("AlohaStyle") && quickStyle != QLatin1String("Basic"))) {
        return;
    }
    const auto apply = [tokens] {
        QGuiApplication::setPalette(paletteFor(tokens->palette(), tokens->dark()));
    };
    apply();
    QObject::connect(tokens, &design::DesignTokens::paletteChanged, tokens, apply);
}

}  // namespace aloha::ui

// SPDX-License-Identifier: MIT
#include "aloha/design/Tokens.h"

#include <algorithm>
#include <cmath>

namespace aloha::design {
namespace {

double channelLuminance(double srgb)
{
    // WCAG 2.2, the sRGB transfer function inverted.
    return srgb <= 0.04045 ? srgb / 12.92 : std::pow((srgb + 0.055) / 1.055, 2.4);
}

}  // namespace

Palette Palette::light()
{
    Palette p;
    p.background     = QColor(QStringLiteral("#ffffff"));
    p.surface        = QColor(QStringLiteral("#ffffff"));
    p.surfaceRaised  = QColor(QStringLiteral("#f2ede9"));
    p.separator      = QColor(QStringLiteral("#e3dcd6"));
    p.sidebarFill    = QColor(QStringLiteral("#f4f0ec"));
    p.label          = QColor(QStringLiteral("#241d19"));
    p.secondaryLabel = QColor(QStringLiteral("#6b5d54"));
    // Raised from the #9a8c83 this started at: against #ffffff that is
    // 2.79:1, which fails AA for body text, and tertiary labels carry
    // handles and timestamps rather than decoration. 12 §3.
    p.tertiaryLabel  = QColor(QStringLiteral("#7c6e65"));
    p.accent         = QColor(QStringLiteral("#d2542a"));
    p.accentMuted    = QColor(QStringLiteral("#fbe7dd"));
    p.destructive    = QColor(QStringLiteral("#c0392b"));
    p.boost          = QColor(QStringLiteral("#2f9e5e"));
    p.favourite      = QColor(QStringLiteral("#a8710f"));
    p.bookmark       = QColor(QStringLiteral("#7c4ddb"));
    return p;
}

Palette Palette::dark()
{
    Palette p;
    p.background     = QColor(QStringLiteral("#1c1917"));
    p.surface        = QColor(QStringLiteral("#1c1917"));
    p.surfaceRaised  = QColor(QStringLiteral("#262120"));
    p.separator      = QColor(QStringLiteral("#332c28"));
    p.sidebarFill    = QColor(QStringLiteral("#211d1b"));
    p.label          = QColor(QStringLiteral("#f6efea"));
    p.secondaryLabel = QColor(QStringLiteral("#b3a79f"));
    // #7d7169 against #1c1917 is 3.36:1 — fine for a boundary, short of AA
    // for the text it is actually used for.
    p.tertiaryLabel  = QColor(QStringLiteral("#948780"));
    p.accent         = QColor(QStringLiteral("#ff8c5a"));
    p.accentMuted    = QColor(QStringLiteral("#3a241b"));
    p.destructive    = QColor(QStringLiteral("#ff6b6b"));
    p.boost          = QColor(QStringLiteral("#5fd08a"));
    p.favourite      = QColor(QStringLiteral("#f2c14e"));
    p.bookmark       = QColor(QStringLiteral("#b28cf0"));
    return p;
}

namespace {

QColor hex(const char* value) { return QColor(QLatin1String(value)); }

/// Fluent (WinUI 3) neutral ramps over Mica, as Windows 11's own apps
/// resolve them: the "Layer" fill for content, the Mica fallback for the
/// navigation pane, TextFillColorPrimary/Secondary/Tertiary.
Palette fluent(bool dark)
{
    Palette p;
    if (dark) {
        p.background = hex("#272727"); p.surface = hex("#2b2b2b");
        p.surfaceRaised = hex("#323232"); p.separator = hex("#3b3b3b");
        p.sidebarFill = hex("#202020");
        p.label = hex("#ffffff"); p.secondaryLabel = hex("#c8c8c8");
        p.tertiaryLabel = hex("#a0a0a0");
        p.accent = hex("#60cdff"); p.destructive = hex("#ff99a4");
    } else {
        p.background = hex("#fbfbfb"); p.surface = hex("#ffffff");
        p.surfaceRaised = hex("#f3f3f3"); p.separator = hex("#e5e5e5");
        p.sidebarFill = hex("#f3f3f3");
        p.label = hex("#1b1b1b"); p.secondaryLabel = hex("#5d5d5d");
        p.tertiaryLabel = hex("#6b6b6b");
        p.accent = hex("#005fb8"); p.destructive = hex("#c42b1c");
    }
    return p;
}

/// libadwaita 1.6+ (GNOME 47+): view_bg for content, sidebar_bg for the
/// sidebar, window_fg and its dimmed forms, destructive_color.
Palette adwaita(bool dark)
{
    Palette p;
    if (dark) {
        p.background = hex("#1d1d20"); p.surface = hex("#1d1d20");
        p.surfaceRaised = hex("#2e2e32"); p.separator = hex("#3a3a3e");
        p.sidebarFill = hex("#2e2e32");
        p.label = hex("#ffffff"); p.secondaryLabel = hex("#c0c0c2");
        p.tertiaryLabel = hex("#949497");
        p.accent = hex("#81b8ff"); p.destructive = hex("#ff938c");
    } else {
        p.background = hex("#ffffff"); p.surface = hex("#ffffff");
        p.surfaceRaised = hex("#ebebed"); p.separator = hex("#dcdcde");
        p.sidebarFill = hex("#ebebed");
        p.label = hex("#2e2e32"); p.secondaryLabel = hex("#5c5c61");
        p.tertiaryLabel = hex("#707075");
        p.accent = hex("#0461be"); p.destructive = hex("#c30000");
    }
    return p;
}

/// Breeze, or whatever colour scheme the person chose in Plasma: the View
/// colours for content, the Window colours for the sidebar.
Palette breeze(bool dark, const SystemColours& system)
{
    const bool known = system.window.isValid() && system.base.isValid()
                    && system.text.isValid();
    const QColor window = known ? system.window : (dark ? hex("#202326") : hex("#eff0f1"));
    const QColor base   = known ? system.base   : (dark ? hex("#141618") : hex("#ffffff"));
    const QColor text   = known ? system.text   : (dark ? hex("#fcfcfc") : hex("#232629"));
    const QColor highlight = system.highlight.isValid() ? system.highlight : hex("#3daee9");
    Palette p;
    p.background = base; p.surface = base; p.surfaceRaised = window;
    p.separator = mix(text, base, 0.18);
    p.sidebarFill = window;
    p.label = text;
    p.secondaryLabel = mix(text, base, 0.72);
    p.tertiaryLabel = mix(text, base, 0.6);
    p.accent = highlight;
    p.destructive = dark ? hex("#ed1515") : hex("#da4453");
    return p;
}

}  // namespace

Palette Palette::forLook(Look look, bool isDark, const SystemColours& system)
{
    Palette p;
    switch (look) {
    case Look::Aloha:   p = forScheme(isDark); break;
    case Look::Fluent:  p = fluent(isDark); break;
    case Look::Adwaita: p = adwaita(isDark); break;
    case Look::Breeze:  p = breeze(isDark, system); break;
    }
    const Palette aloha = forScheme(isDark);
    if (look != Look::Aloha) {
        if (system.accent.isValid()) {
            p.accent = system.accent;
        }
        // 05 §3 — boost green, favourite amber and bookmark violet carry
        // meaning and stay Aloha's on every look.
        p.boost = aloha.boost;
        p.favourite = aloha.favourite;
        p.bookmark = aloha.bookmark;
    }
    // The accent's tint, before the accent itself is moved for legibility:
    // a tint of the colour the person chose, not of its darkened twin.
    if (look != Look::Aloha) {
        p.accentMuted = mix(p.accent, p.background, isDark ? 0.24 : 0.14);
    }
    // 12 §3 — whatever came in, the text roles hold AA against both grounds
    // text sits on.
    const auto legible = [&p](QColor c) {
        c = withContrast(c, p.background, kContrastBodyAA);
        return withContrast(c, p.surface, kContrastBodyAA);
    };
    p.label = legible(p.label);
    p.secondaryLabel = legible(p.secondaryLabel);
    p.tertiaryLabel = legible(p.tertiaryLabel);
    p.accent = legible(p.accent);
    p.destructive = legible(p.destructive);
    p.boost = legible(p.boost);
    p.favourite = legible(p.favourite);
    p.bookmark = legible(p.bookmark);
    return p;
}

QColor mix(const QColor& a, const QColor& b, double amount)
{
    const QColor x = a.toRgb();
    const QColor y = b.toRgb();
    const double t = std::clamp(amount, 0.0, 1.0);
    const auto blend = [t](float u, float v) {
        return static_cast<float>(static_cast<double>(u) * t
                                  + static_cast<double>(v) * (1.0 - t));
    };
    return QColor::fromRgbF(blend(x.redF(), y.redF()), blend(x.greenF(), y.greenF()),
                            blend(x.blueF(), y.blueF()), 1.0F);
}

QColor withContrast(const QColor& colour, const QColor& background, double target)
{
    if (!colour.isValid() || !background.isValid()
        || contrastRatio(colour, background) >= target) {
        return colour;
    }
    // Move towards whichever end of the lightness scale the background is
    // furthest from, a step at a time, keeping hue and saturation.
    const bool darken = relativeLuminance(background) > 0.18;
    const QColor end = darken ? QColor(Qt::black) : QColor(Qt::white);
    QColor candidate = colour;
    for (int step = 1; step <= 40; ++step) {
        candidate = mix(end, colour, step / 40.0);
        if (contrastRatio(candidate, background) >= target) {
            break;
        }
    }
    return candidate;
}

double TypeScale::clampScale(double scale)
{
    if (!std::isfinite(scale)) {
        return 1.0;
    }
    return std::clamp(scale, kMinScale, kMaxScale);
}

double relativeLuminance(const QColor& colour)
{
    // redF() and friends are float; the promotion is deliberate and written
    // out, because -Wdouble-promotion is an error in CI and a silent one here
    // would be indistinguishable from an accidental one elsewhere.
    const QColor rgb = colour.toRgb();
    return 0.2126 * channelLuminance(static_cast<double>(rgb.redF()))
         + 0.7152 * channelLuminance(static_cast<double>(rgb.greenF()))
         + 0.0722 * channelLuminance(static_cast<double>(rgb.blueF()));
}

double contrastRatio(const QColor& foreground, const QColor& background)
{
    const double a = relativeLuminance(foreground);
    const double b = relativeLuminance(background);
    const double lighter = std::max(a, b);
    const double darker  = std::min(a, b);
    return (lighter + 0.05) / (darker + 0.05);
}

}  // namespace aloha::design

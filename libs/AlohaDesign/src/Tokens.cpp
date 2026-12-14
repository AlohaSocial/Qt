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

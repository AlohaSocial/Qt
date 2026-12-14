// SPDX-License-Identifier: MIT
#pragma once

// 05 §3 — semantic roles only in view code; never a literal colour in a view.
// The roles used to live as literals in Theme.qml, which meant nothing could
// assert anything about them. They live here now: a plain value type a test
// can read, so the contrast requirements in 12 §3 are checked by the build
// rather than by eye.
//
// Theme.qml is still the QML-facing surface. It reads these values through
// DesignTokens and keeps the computed roles — premultiplication for vibrancy,
// the text scale — because those depend on window state this library has no
// business knowing about.

#include <QColor>
#include <QString>

namespace aloha::design {

/// One resolved colour scheme. Every role is defined for light and dark, and
/// 05 §3's meaning-carrying trio — boost green, favourite amber, bookmark
/// violet — never moves between them by more than legibility requires.
struct Palette {
    QColor background;
    QColor surface;
    QColor surfaceRaised;
    QColor separator;
    QColor sidebarFill;

    QColor label;
    QColor secondaryLabel;
    QColor tertiaryLabel;

    QColor accent;
    QColor accentMuted;
    QColor destructive;

    QColor boost;
    QColor favourite;
    QColor bookmark;

    [[nodiscard]] static Palette light();
    [[nodiscard]] static Palette dark();
    [[nodiscard]] static Palette forScheme(bool isDark)
    {
        return isDark ? dark() : light();
    }
};

/// 05 §3 — a named scale, as multipliers of a base size, never fixed points
/// in a view.
struct TypeScale {
    double caption  = 0.85;
    double footnote = 0.92;
    double body     = 1.00;
    double headline = 1.00;
    double title3   = 1.08;
    double title1   = 1.50;

    /// 12 §3 — the app's own text scale, which is the Dynamic Type stand-in
    /// Qt does not provide. Clamped: below 0.8 the hit targets stop being
    /// reachable and above 2.0 the three-column layout cannot hold.
    static constexpr double kMinScale = 0.8;
    static constexpr double kMaxScale = 2.0;
    [[nodiscard]] static double clampScale(double);
};

/// 05 §3 — the spacing ramp. Named, not arbitrary.
struct Spacing {
    static constexpr int s1 = 4;
    static constexpr int s2 = 8;
    static constexpr int s3 = 12;
    static constexpr int s4 = 16;
    static constexpr int s5 = 24;
    static constexpr int s6 = 32;
};

/// 12 §3 — WCAG 2.2 relative luminance and contrast ratio. Present so the
/// accessibility claim is a test rather than an intention: the Apple app gets
/// its contrast guarantees from the system palette and this one does not.
[[nodiscard]] double relativeLuminance(const QColor&);
[[nodiscard]] double contrastRatio(const QColor& foreground, const QColor& background);

/// AA for body text is 4.5:1; AA for text at 18pt or 14pt bold, and for UI
/// component boundaries, is 3:1.
inline constexpr double kContrastBodyAA  = 4.5;
inline constexpr double kContrastLargeAA = 3.0;

}  // namespace aloha::design

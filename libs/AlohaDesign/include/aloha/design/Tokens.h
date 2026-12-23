// SPDX-License-Identifier: GPL-3.0-or-later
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

/// 05 §2 — whose colours the app wears. Aloha's own warm palette, or the
/// platform's: Windows 11 (Fluent), GNOME (libadwaita) or KDE Plasma
/// (Breeze, read from the person's colour scheme). The content layer's
/// roles are the same in each; only their values move.
enum class Look { Aloha, Fluent, Adwaita, Breeze };

/// G81 — a theme on top of the look: warmer grounds, high contrast (AAA
/// text, firmer separators), Dim (a soft blue-grey dark) and Black (true
/// black for OLED). Standard is the look as it is.
enum class Variant { Standard, Warm, HighContrast, Dim, Black };

/// What the desktop says about its colours, as far as it says anything.
/// An invalid colour means "not known"; each look has its own defaults.
struct SystemColours {
    /// The person's accent colour (Windows, GNOME 47+, KDE, macOS).
    QColor accent;
    /// A full colour scheme, where the desktop has one (KDE's kdeglobals
    /// through the platform theme). Used by the Breeze look only.
    QColor window;
    QColor base;
    QColor text;
    QColor highlight;
};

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
    /// The palette a look wears in a scheme. Every text role is brought to
    /// AA against the background and the surface whatever accent or colour
    /// scheme the desktop hands in — a yellow accent is darkened for text,
    /// not refused.
    [[nodiscard]] static Palette forLook(Look, bool isDark, const SystemColours& = {});
    /// `base` re-grounded for a variant. Text keeps AA, or AAA for high
    /// contrast, against the new grounds; meaning colours keep their hue.
    [[nodiscard]] static Palette withVariant(Palette base, Variant, bool isDark);
};

/// `colour` moved in lightness, keeping its hue, until it reaches `target`
/// contrast against `background` (or as near as black or white gets).
[[nodiscard]] QColor withContrast(const QColor& colour, const QColor& background,
                                  double target);
/// `a` over `b` at `amount` (0 = b, 1 = a), opaque.
[[nodiscard]] QColor mix(const QColor& a, const QColor& b, double amount);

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
/// Text on the accent: white, as GNOME, Plasma, Windows and macOS all draw
/// it, unless the accent is so light that white stops being readable (a
/// yellow accent, or the ones of dark mode): then black.
[[nodiscard]] QColor accentText(const QColor& accent);

/// AA for body text is 4.5:1; AA for text at 18pt or 14pt bold, and for UI
/// component boundaries, is 3:1.
inline constexpr double kContrastBodyAA  = 4.5;
inline constexpr double kContrastLargeAA = 3.0;

}  // namespace aloha::design

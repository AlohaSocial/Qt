// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 05 §2 — the Qt Quick style draws controls from the application palette.
// Where the style is the app's own (AlohaStyle) or Basic, the palette is
// made from the design tokens, so a control can never disagree with the
// content around it (a dark tab in a light window). Fluent and KDE's style
// bring their own palettes and are left alone.

#include "aloha/design/Tokens.h"

#include <QPalette>

namespace aloha::design {
class DesignTokens;
}

namespace aloha::ui {

/// Every role, in the Active, Inactive and Disabled groups.
[[nodiscard]] QPalette paletteFor(const design::Palette&, bool dark);

/// Keeps the application palette equal to paletteFor(tokens) while the
/// given Quick style is one that should follow it.
void followTokens(design::DesignTokens* tokens, const QString& quickStyle);

}  // namespace aloha::ui

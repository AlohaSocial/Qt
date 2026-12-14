// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// G50 — the eight photo adjustments docs/00 §6 promises (Apple's set):
// original, mono, noir, warm, cool, vivid, faded, sepia. Applied to the
// picture's pixels before it is uploaded; the original file is kept so the
// choice can change.

#include <QImage>
#include <QStringList>

namespace aloha::ui {

[[nodiscard]] QStringList photoFilterNames();
/// `image` with the named filter; an unknown name returns it unchanged.
[[nodiscard]] QImage applyPhotoFilter(const QImage& image, const QString& name);

}  // namespace aloha::ui

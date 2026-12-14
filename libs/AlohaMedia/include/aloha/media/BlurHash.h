// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 01 §1 — written in-tree rather than depended on. The blurhash placeholder is
// painted immediately so there is no layout shift when the real image
// arrives; 05 §4 makes that a hard requirement.

#include <QImage>
#include <QString>

namespace aloha::media {

class BlurHash {
public:
    /// Decodes to an image of the requested size. An invalid hash returns a
    /// null QImage rather than throwing: a missing placeholder is a cosmetic
    /// loss, and losing the row is not.
    [[nodiscard]] static QImage decode(const QString& hash, int width, int height,
                                       double punch = 1.0);

    /// The aspect ratio a hash implies, when the attachment carried no
    /// meta.original dimensions — 05 §4's second fallback before 4:3.
    [[nodiscard]] static bool isValid(const QString& hash);
};

}  // namespace aloha::media

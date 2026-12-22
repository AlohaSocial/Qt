// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "aloha/models/Status.h"

#include <QString>
#include <QVariantMap>

#include <optional>

// What a watch page says about a video beyond its picture: the facts, the
// chapters and the author's line about supporting them, as Nextcloud Social
// carries them on a post as `video` (PeerTubeService::videoMeta), and the
// chapters people write into a description on any server.
namespace aloha::ui::video {

/// `m:ss`, `mm:ss` or `h:mm:ss` in seconds.
[[nodiscard]] std::optional<double> secondsIn(const QString& clock);
/// Seconds the way a chapter list writes them: 1:02, 1:02:03.
[[nodiscard]] QString clock(double seconds);
/// [{start, clock, title}] from lines that begin with a time. Empty for
/// fewer than two: one time is a reference, not a table of contents.
[[nodiscard]] QVariantList chaptersIn(const QString& plainText);
/// Text somebody wrote, safe to show as StyledText, its web addresses links.
[[nodiscard]] QString withLinks(const QString& plainText);
/// {title, description (styled), facts: [text], chapters, support (styled)}.
[[nodiscard]] QVariantMap details(const models::Status& status);

}  // namespace aloha::ui::video

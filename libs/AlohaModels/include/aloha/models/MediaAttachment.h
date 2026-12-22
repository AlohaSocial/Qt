// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "aloha/models/Enums.h"
#include "aloha/models/Json.h"

#include <QSize>

namespace aloha::models {

/// meta.original / meta.small. Nextcloud Social fills this only for what it
/// probed, so every field is optional and the Shorts classifier has a deferred
/// path for when they are absent — see 06 §4.
struct MediaMeta {
    std::optional<int>    width;
    std::optional<int>    height;
    std::optional<double> aspect;
    std::optional<double> duration;   // seconds, video and audio
    std::optional<double> frameRate;
    std::optional<int>    bitrate;

    [[nodiscard]] std::optional<double> effectiveAspect() const;

    static MediaMeta fromJson(const QJsonObject&);
    [[nodiscard]] QJsonObject toJson() const;
};

struct MediaAttachment {
    QString        id;
    AttachmentKind kind = AttachmentKind::Unknown;
    QString        kindRaw;           // 04 §2 rule 3: the raw string survives
    QUrl           url;
    std::optional<QUrl> previewUrl;   // for a video, its poster frame
    std::optional<QUrl> remoteUrl;
    std::optional<QUrl> textUrl;

    /// 06 §3 source ladder step 1 — the local transcoding ladder's master
    /// playlist, present only where the administrator enabled video_ladder
    /// and the job has run. Adaptive, so always preferred.
    std::optional<QUrl> hlsUrl;

    /// Nextcloud Social's `media_type`: the file's own type. Mastodon has none.
    QString mimeType;

    QString description;              // alt text; travels as ActivityPub `name`
    QString blurhash;

    MediaMeta original;
    MediaMeta small;

    [[nodiscard]] bool hasDescription() const { return !description.trimmed().isEmpty(); }
    [[nodiscard]] bool isVisual() const;
    /// The smaller picture: a photo's thumbnail, a video's still. Empty where
    /// there is none; a server without a still names the video itself, which
    /// is not one.
    [[nodiscard]] QUrl still() const;
    /// Its size in pixels, stated or worked out: Nextcloud Social fits what
    /// it shrinks into 800 × 800 and says so only for some.
    [[nodiscard]] QSize stillSize() const;
    /// It moves by itself: a gifv, or a picture that is a GIF.
    [[nodiscard]] bool isAnimated() const;

    static Decoded<MediaAttachment> fromJson(const QJsonObject&);
    [[nodiscard]] QJsonObject toJson() const;
};

}  // namespace aloha::models

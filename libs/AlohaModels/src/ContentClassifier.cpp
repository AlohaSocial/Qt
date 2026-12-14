// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/models/ContentClassifier.h"

namespace aloha::models {
namespace {

bool allImages(const QList<MediaAttachment>& atts)
{
    if (atts.isEmpty()) {
        return false;
    }
    for (const MediaAttachment& a : atts) {
        if (a.kind != AttachmentKind::Image) {
            return false;
        }
    }
    return true;
}

bool isShortByMeasurements(double aspect, double duration)
{
    if (duration > ContentClassifier::kMaxShortDuration) {
        return false;
    }
    // Either the aspect test passes, or the duration is short enough to
    // promote a status that fails it.
    return aspect <= ContentClassifier::kMaxShortAspect
        || duration <= ContentClassifier::kShortDurationOverride;
}

}  // namespace

bool ContentClassifier::hasShortTag(const Status& status)
{
    static const QStringList kTags{
        QStringLiteral("loops"), QStringLiteral("short"),
        QStringLiteral("shorts"), QStringLiteral("reel")};
    for (const Tag& t : status.tags) {
        if (kTags.contains(t.name.toLower())) {
            return true;
        }
    }
    // The tag may not have been extracted into `tags` by every server, so the
    // body is checked too.
    const QString lower = status.content.toLower();
    for (const QString& t : kTags) {
        if (lower.contains(u'#' + t)) {
            return true;
        }
    }
    return false;
}

ContentClassifier::Result ContentClassifier::classify(const Status& source)
{
    const Status& status = source.displayed();
    Result r;

    const QList<MediaAttachment>& atts = status.attachments;

    if (atts.isEmpty()) {
        // 06 §7 — News is a link card with no media. The mode itself is gated
        // on the server's only_news filter, but the kind is still useful for
        // rendering a card-led row.
        r.kind = status.card.has_value() ? ContentKind::News : ContentKind::Text;
        return r;
    }

    // Audio: any audio attachment wins, because an audio post with a cover
    // image is still an audio post.
    for (const MediaAttachment& a : atts) {
        if (a.kind == AttachmentKind::Audio) {
            r.kind = ContentKind::Audio;
            r.primaryDuration = a.original.duration;
            return r;
        }
    }

    if (allImages(atts)) {
        r.kind = ContentKind::Photo;
        r.primaryAspect = atts.front().original.effectiveAspect();
        return r;
    }

    // Find the video-ish attachment.
    const MediaAttachment* video = nullptr;
    int videoCount = 0;
    for (const MediaAttachment& a : atts) {
        if (a.kind == AttachmentKind::Video || a.kind == AttachmentKind::Gifv) {
            video = &a;
            ++videoCount;
        }
    }
    if (video == nullptr) {
        r.kind = ContentKind::Text;
        return r;
    }

    r.primaryAspect   = video->original.effectiveAspect();
    r.primaryDuration = video->original.duration;

    // A short carries exactly one video attachment. Several videos is a video
    // post however short they are.
    const bool single = (videoCount == 1 && atts.size() == 1);
    if (!single) {
        r.kind = ContentKind::Video;
        return r;
    }

    const bool tagged = hasShortTag(status);

    if (!r.primaryAspect.has_value() || !r.primaryDuration.has_value()) {
        // 06 §4 — Nextcloud Social fills meta only for what it probed. Defer:
        // provisionally not a Short, reclassified once the player knows.
        // A tagged status is taken at its word rather than deferred, since the
        // poster has said what it is.
        if (tagged) {
            r.kind = ContentKind::Short;
            return r;
        }
        r.kind     = ContentKind::Video;
        r.deferred = true;
        return r;
    }

    const bool byMeasure = isShortByMeasurements(*r.primaryAspect, *r.primaryDuration);
    // A tag promotes a status that fails the aspect test, but never one that
    // exceeds the duration ceiling — a tagged 20-minute video is not a short.
    const bool promoted = tagged && *r.primaryDuration <= kMaxShortDuration;

    r.kind = (byMeasure || promoted) ? ContentKind::Short : ContentKind::Video;
    return r;
}

ContentKind ContentClassifier::reclassify(const Status& status, double width,
                                          double height, double duration)
{
    if (height <= 0.0) {
        return ContentKind::Video;
    }
    const double aspect = width / height;
    const bool tagged   = hasShortTag(status.displayed());
    const bool promoted = tagged && duration <= kMaxShortDuration;
    return (isShortByMeasurements(aspect, duration) || promoted) ? ContentKind::Short
                                                                 : ContentKind::Video;
}

}  // namespace aloha::models

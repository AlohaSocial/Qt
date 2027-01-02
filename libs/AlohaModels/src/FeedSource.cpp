// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/models/FeedSource.h"

namespace aloha::models {

bool FeedSource::serverNarrows(FeedMode mode, const ServerCapabilities& caps)
{
    switch (mode) {
    case FeedMode::Photos: return caps.onlyMediaFilter;
    case FeedMode::News:   return caps.onlyNewsFilter;
    case FeedMode::Video:  return caps.onlyVideoFilter;
    case FeedMode::Shorts:
        // The current Aloha server can classify before pagination. Older
        // servers fall back to the client's measurements and tags.
        return caps.onlyShortFilter;
    case FeedMode::Home:
    case FeedMode::Audio:
        return false;
    }
    return false;
}

int FeedSource::overFetchFactor(FeedMode mode, const ServerCapabilities& caps)
{
    if (serverNarrows(mode, caps)) {
        return 1;
    }
    switch (mode) {
    case FeedMode::Photos: return 3;
    case FeedMode::Video:  return 5;
    case FeedMode::Shorts: return caps.onlyVideoFilter ? 3 : 8;
    case FeedMode::Audio:  return 5;
    case FeedMode::News:   return 1;   // hidden where unsupported
    case FeedMode::Home:   return 1;
    }
    return 1;
}

bool FeedSource::isAvailable(FeedMode mode, const ServerCapabilities& caps)
{
    // News is the only mode with no client-side equivalent worth faking, so
    // it is the only one that can be absent.
    return mode != FeedMode::News || caps.onlyNewsFilter;
}

bool FeedSource::resultsMayBeSparse(FeedMode mode, const ServerCapabilities& caps)
{
    return mode != FeedMode::Home && !serverNarrows(mode, caps);
}

bool FeedSource::matches(FeedMode mode, const Status& source)
{
    const Status& s = source.displayed();

    switch (mode) {
    case FeedMode::Home:
        return true;

    case FeedMode::Photos: {
        // Statuses whose attachments are *all* images — a post mixing a
        // photograph and a video is a video post.
        if (s.attachments.isEmpty()) {
            return false;
        }
        for (const MediaAttachment& a : s.attachments) {
            if (a.kind != AttachmentKind::Image) {
                return false;
            }
        }
        return true;
    }

    case FeedMode::Video: {
        // Anything carrying a video, except what Shorts would claim: the two
        // modes must not show the same clip twice.
        bool hasVideo = false;
        for (const MediaAttachment& a : s.attachments) {
            if (a.kind == AttachmentKind::Video || a.kind == AttachmentKind::Gifv) {
                hasVideo = true;
                break;
            }
        }
        if (!hasVideo) {
            return false;
        }
        return ContentClassifier::classify(s).kind != ContentKind::Short;
    }

    case FeedMode::Shorts:
        return ContentClassifier::classify(s).kind == ContentKind::Short;

    case FeedMode::Audio:
        for (const MediaAttachment& a : s.attachments) {
            if (a.kind == AttachmentKind::Audio) {
                return true;
            }
        }
        return false;

    case FeedMode::News:
        // Server-side only; a client-side guess would be a link card, which
        // is not the same thing.
        return s.card.has_value() && s.attachments.isEmpty();
    }
    return true;
}

QString FeedSource::timelineKey(FeedMode mode, const QString& source)
{
    if (mode == FeedMode::Home) {
        return source;
    }
    return QStringLiteral("mode:%1:%2").arg(feedModeToString(mode), source);
}

}  // namespace aloha::models

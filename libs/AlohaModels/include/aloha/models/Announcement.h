// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// G17 — what a server's team announces to everyone: GET /api/v1/announcements.

#include "aloha/models/Json.h"

#include <QList>

namespace aloha::models {

struct AnnouncementReaction {
    QString name;            // a Unicode emoji, or a custom emoji's shortcode
    int     count = 0;
    bool    me = false;
    std::optional<QUrl> url; // custom emoji only
};

struct Announcement {
    QString id;
    QString content;         // HTML
    std::optional<QDateTime> startsAt;
    std::optional<QDateTime> endsAt;
    bool allDay = false;
    std::optional<QDateTime> publishedAt;
    std::optional<QDateTime> updatedAt;
    /// The server's own "you have dismissed this".
    bool read = false;
    QList<AnnouncementReaction> reactions;

    static Decoded<Announcement> fromJson(const QJsonObject&);
};

}  // namespace aloha::models

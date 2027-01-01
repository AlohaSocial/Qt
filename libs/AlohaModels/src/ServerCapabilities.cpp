// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/models/ServerCapabilities.h"

namespace aloha::models {

bool ServerCapabilities::isNextcloudSocial() const
{
    return softwareName.compare(QStringLiteral("nextcloud social"),
                                Qt::CaseInsensitive) == 0;
}

bool ServerCapabilities::supportsMode(FeedMode mode) const
{
    switch (mode) {
    case FeedMode::News:
        return onlyNewsFilter;
    case FeedMode::Home:
    case FeedMode::Photos:
    case FeedMode::Video:
    case FeedMode::Shorts:
    case FeedMode::Audio:
        // These degrade to client-side filtering with over-fetching (06 §2),
        // so they work everywhere, just more sparsely.
        return true;
    }
    return true;
}

bool ServerCapabilities::advertisesShortFilter(const QJsonObject& config)
{
    const QJsonObject features = config.value(u"features").toObject();
    const QJsonObject limits = config.value(u"limits").toObject();
    return features.value(u"shorts").toBool(false)
        && limits.value(u"short_max_duration").toDouble() > 0
        && limits.value(u"short_max_aspect_ratio").toDouble() > 0;
}

ServerCapabilities ServerCapabilities::fromInstance(const Instance& instance,
                                                    const QUrl& apiBase)
{
    ServerCapabilities c;
    c.apiBase         = apiBase;
    c.softwareVersion = instance.version;
    c.streamingUrl    = instance.streamingApi;
    c.webPushVapidKey = instance.vapidKey;
    c.translation     = instance.translationEnabled;
    c.limits          = instance.limits;
    c.localFeedAccess  = instance.localFeedAccess;
    c.remoteFeedAccess = instance.remoteFeedAccess;
    return c;
}

bool ServerCapabilities::feedSourceAvailable(const QString& source, bool signedIn) const
{
    if (source == QLatin1String("home")) {
        return signedIn;
    }
    const QString access = source == QLatin1String("local") ? localFeedAccess
                         : source == QLatin1String("federated") ? remoteFeedAccess
                                                                : QStringLiteral("disabled");
    if (access == QLatin1String("disabled")) {
        return false;
    }
    return signedIn || access != QLatin1String("authenticated");
}

QJsonObject ServerCapabilities::toJson() const
{
    QJsonObject o;
    o[u"_v"]               = 1;
    o[u"api_base"]         = apiBase.toString();
    o[u"software_name"]    = softwareName;
    o[u"software_version"] = softwareVersion;
    if (mastodonApiVersion) { o[u"mastodon_api_version"] = *mastodonApiVersion; }
    if (streamingUrl)    { o[u"streaming_url"] = streamingUrl->toString(); }
    if (webPushVapidKey) { o[u"vapid_key"]     = *webPushVapidKey; }
    o[u"grouped_notifications"] = groupedNotifications;
    o[u"notification_policy"]   = notificationPolicy;
    o[u"filters_v2"]            = filtersV2;
    o[u"edit_history"]          = editHistory;
    o[u"translation"]           = translation;
    o[u"only_media_filter"]     = onlyMediaFilter;
    o[u"only_video_filter"]     = onlyVideoFilter;
    o[u"only_short_filter"]     = onlyShortFilter;
    o[u"only_news_filter"]      = onlyNewsFilter;
    o[u"hls_ladder"]            = hlsLadder;
    o[u"watch_positions"]       = watchPositions;
    o[u"stories"]               = stories;
    o[u"collections"]           = collections;
    o[u"emoji_reactions"]       = emojiReactions;
    o[u"quote_posts"]           = quotePosts;
    o[u"media_from_nextcloud_files"] = mediaFromNextcloudFiles;
    o[u"preferences_write"]     = preferencesWrite;
    o[u"nextcloud_connected"]   = nextcloudConnected;
    o[u"limits"]                = limits.toJson();
    o[u"local_feed_access"]     = localFeedAccess;
    o[u"remote_feed_access"]    = remoteFeedAccess;
    QJsonObject langs;
    for (auto it = translationLanguages.constBegin();
         it != translationLanguages.constEnd(); ++it) {
        langs[it.key()] = QJsonArray::fromStringList(it.value());
    }
    o[u"translation_languages"] = langs;
    return o;
}

ServerCapabilities ServerCapabilities::fromJson(const QJsonObject& o)
{
    ServerCapabilities c;
    c.apiBase         = QUrl(readString(o[u"api_base"]));
    c.softwareName    = readString(o[u"software_name"]);
    c.softwareVersion = readString(o[u"software_version"]);
    if (o.contains(u"mastodon_api_version")) {
        c.mastodonApiVersion = readInt(o[u"mastodon_api_version"]);
    }
    c.streamingUrl    = readUrl(o[u"streaming_url"]);
    if (const QString k = readString(o[u"vapid_key"]); !k.isEmpty()) {
        c.webPushVapidKey = k;
    }
    c.groupedNotifications = readBool(o[u"grouped_notifications"]);
    c.notificationPolicy   = readBool(o[u"notification_policy"]);
    c.filtersV2            = readBool(o[u"filters_v2"]);
    c.editHistory          = readBool(o[u"edit_history"]);
    c.translation          = readBool(o[u"translation"]);
    c.onlyMediaFilter      = readBool(o[u"only_media_filter"]);
    c.onlyVideoFilter      = readBool(o[u"only_video_filter"]);
    c.onlyShortFilter      = readBool(o[u"only_short_filter"]);
    c.onlyNewsFilter       = readBool(o[u"only_news_filter"]);
    c.hlsLadder            = readBool(o[u"hls_ladder"]);
    c.watchPositions       = readBool(o[u"watch_positions"]);
    c.stories              = readBool(o[u"stories"]);
    c.collections          = readBool(o[u"collections"]);
    c.emojiReactions       = readBool(o[u"emoji_reactions"]);
    c.quotePosts           = readBool(o[u"quote_posts"]);
    c.mediaFromNextcloudFiles = readBool(o[u"media_from_nextcloud_files"]);
    c.preferencesWrite     = readBool(o[u"preferences_write"]);
    c.nextcloudConnected   = readBool(o[u"nextcloud_connected"]);
    c.limits               = ServerLimits::fromJson(readObject(o[u"limits"]));
    c.localFeedAccess      = readString(o[u"local_feed_access"]);
    c.remoteFeedAccess     = readString(o[u"remote_feed_access"]);
    const QJsonObject langs = readObject(o[u"translation_languages"]);
    for (auto it = langs.constBegin(); it != langs.constEnd(); ++it) {
        QStringList targets;
        for (const QJsonValue& v : readArray(it.value())) {
            targets.push_back(v.toString());
        }
        c.translationLanguages.insert(it.key(), targets);
    }
    return c;
}

}  // namespace aloha::models

// SPDX-License-Identifier: MIT
#include "aloha/models/Instance.h"

#include <algorithm>

namespace aloha::models {

ServerLimits ServerLimits::fromInstanceJson(const QJsonObject& instance)
{
    ServerLimits l;
    // 04 §2 rule 2: configuration is an object, never [], on Nextcloud Social.
    // Other servers are less careful, so readObject absorbs [].
    const QJsonObject config = readObject(instance[u"configuration"]);

    const QJsonObject statuses = readObject(config[u"statuses"]);
    l.maxCharacters = readInt(statuses[u"max_characters"], l.maxCharacters);
    l.charactersReservedPerUrl =
        readInt(statuses[u"characters_reserved_per_url"], l.charactersReservedPerUrl);
    l.maxMediaAttachments =
        readInt(statuses[u"max_media_attachments"], l.maxMediaAttachments);

    const QJsonObject media = readObject(config[u"media_attachments"]);
    if (media.contains(u"image_size_limit")) {
        l.imageSizeLimit = static_cast<qint64>(readDouble(media[u"image_size_limit"]));
    }
    if (media.contains(u"video_size_limit")) {
        l.videoSizeLimit = static_cast<qint64>(readDouble(media[u"video_size_limit"]));
    }
    for (const QJsonValue& v : readArray(media[u"supported_mime_types"])) {
        l.supportedMimeTypes.push_back(v.toString());
    }

    const QJsonObject polls = readObject(config[u"polls"]);
    l.maxPollOptions = readInt(polls[u"max_options"], l.maxPollOptions);
    l.maxPollCharactersPerOption =
        readInt(polls[u"max_characters_per_option"], l.maxPollCharactersPerOption);
    l.minPollExpiration = readInt(polls[u"min_expiration"], l.minPollExpiration);
    l.maxPollExpiration = readInt(polls[u"max_expiration"], l.maxPollExpiration);
    return l;
}

QJsonObject ServerLimits::toJson() const
{
    QJsonObject o;
    o[u"max_characters"]              = maxCharacters;
    o[u"characters_reserved_per_url"] = charactersReservedPerUrl;
    o[u"max_media_attachments"]       = maxMediaAttachments;
    o[u"image_size_limit"]            = static_cast<double>(imageSizeLimit);
    o[u"video_size_limit"]            = static_cast<double>(videoSizeLimit);
    o[u"max_poll_options"]            = maxPollOptions;
    o[u"supported_mime_types"] = QJsonArray::fromStringList(supportedMimeTypes);
    return o;
}

ServerLimits ServerLimits::fromJson(const QJsonObject& o)
{
    ServerLimits l;
    l.maxCharacters = readInt(o[u"max_characters"], l.maxCharacters);
    l.charactersReservedPerUrl =
        readInt(o[u"characters_reserved_per_url"], l.charactersReservedPerUrl);
    l.maxMediaAttachments = readInt(o[u"max_media_attachments"], l.maxMediaAttachments);
    if (o.contains(u"image_size_limit")) {
        l.imageSizeLimit = static_cast<qint64>(readDouble(o[u"image_size_limit"]));
    }
    if (o.contains(u"video_size_limit")) {
        l.videoSizeLimit = static_cast<qint64>(readDouble(o[u"video_size_limit"]));
    }
    l.maxPollOptions = readInt(o[u"max_poll_options"], l.maxPollOptions);
    for (const QJsonValue& v : readArray(o[u"supported_mime_types"])) {
        l.supportedMimeTypes.push_back(v.toString());
    }
    return l;
}

int readBreakReminderMinutes(const QJsonObject& instance)
{
    const QJsonValue value =
        readObject(readObject(instance[u"configuration"])[u"wellbeing"])
            [u"break_reminder_minutes"];
    // Absent is the common case on any server that is not Aloha Social, and
    // means "use the default", never "off". Only an explicit number can turn
    // the reminder off.
    if (!value.isDouble() && !value.isString()) {
        return kDefaultBreakReminderMinutes;
    }
    const int minutes = readInt(value, kDefaultBreakReminderMinutes);
    return std::max(minutes, 0);
}

namespace {

void readRules(const QJsonObject& o, Instance& i)
{
    for (const QJsonValue& v : readArray(o[u"rules"])) {
        const QJsonObject r = readObject(v);
        InstanceRule rule;
        rule.id   = readId(r[u"id"]);
        rule.text = readString(r[u"text"]);
        rule.hint = readString(r[u"hint"]);
        if (!rule.text.isEmpty()) {
            i.rules.push_back(rule);
        }
    }
}

/// An empty string or an absent key both mean "no push" / "no streaming".
std::optional<QString> nonEmpty(const QJsonValue& v)
{
    const QString s = readString(v);
    return s.isEmpty() ? std::nullopt : std::optional{s};
}

}  // namespace

Decoded<Instance> Instance::fromJsonV2(const QJsonObject& o)
{
    Instance i;
    i.domain = readString(o[u"domain"]);
    i.title  = readString(o[u"title"]);
    if (i.domain.isEmpty() && i.title.isEmpty()) {
        return std::unexpected(DecodeError{QStringLiteral("/domain"),
                                           QStringLiteral("missing")});
    }
    i.description      = readString(o[u"description"]);
    i.shortDescription = i.description;
    i.version          = readString(o[u"version"]);
    i.sourceUrl        = readString(o[u"source_url"]);
    i.thumbnail        = readUrl(readObject(o[u"thumbnail"])[u"url"]);

    const QJsonObject usage = readObject(o[u"usage"]);
    i.userCount = readInt(readObject(usage[u"users"])[u"active_month"]);

    const QJsonObject registrations = readObject(o[u"registrations"]);
    i.registrationsEnabled = readBool(registrations[u"enabled"]);
    i.approvalRequired     = readBool(registrations[u"approval_required"]);

    // 02 §3 / 08 §1 — {} means no streaming, "" means no push. Both are
    // deliberate signals rather than omissions.
    i.streamingApi = readUrl(readObject(o[u"configuration"])[u"urls"].toObject()[u"streaming"]);
    if (!i.streamingApi) {
        i.streamingApi = readUrl(readObject(o[u"urls"])[u"streaming_api"]);
    }
    i.vapidKey = nonEmpty(o[u"vapid_key"]);

    const QJsonObject translation =
        readObject(readObject(o[u"configuration"])[u"translation"]);
    i.translationEnabled = readBool(translation[u"enabled"]);
    i.breakReminderMinutes = readBreakReminderMinutes(o);
    const QJsonObject liveFeeds = readObject(
        readObject(readObject(o[u"configuration"])[u"timelines_access"])[u"live_feeds"]);
    i.localFeedAccess  = readString(liveFeeds[u"local"]);
    i.remoteFeedAccess = readString(liveFeeds[u"remote"]);

    i.limits = ServerLimits::fromInstanceJson(o);
    readRules(o, i);
    if (o.contains(u"contact")) {
        const QJsonObject contact = readObject(o[u"contact"]);
        if (auto a = Account::fromJson(readObject(contact[u"account"]))) {
            i.contactAccount = std::move(a.value());
        }
    }
    return i;
}

Decoded<Instance> Instance::fromJsonV1(const QJsonObject& o)
{
    Instance i;
    i.domain = readString(o[u"uri"]);
    i.title  = readString(o[u"title"]);
    if (i.domain.isEmpty() && i.title.isEmpty()) {
        return std::unexpected(DecodeError{QStringLiteral("/uri"),
                                           QStringLiteral("missing")});
    }
    i.description      = readString(o[u"description"]);
    i.shortDescription = readString(o[u"short_description"], i.description);
    i.version          = readString(o[u"version"]);
    i.thumbnail        = readUrl(o[u"thumbnail"]);

    const QJsonObject stats = readObject(o[u"stats"]);
    i.userCount   = readInt(stats[u"user_count"]);
    i.statusCount = readInt(stats[u"status_count"]);

    i.registrationsEnabled = readBool(o[u"registrations"]);
    i.approvalRequired     = readBool(o[u"approval_required"]);
    i.streamingApi = readUrl(readObject(o[u"urls"])[u"streaming_api"]);
    i.vapidKey     = nonEmpty(o[u"vapid_key"]);
    i.limits       = ServerLimits::fromInstanceJson(o);
    i.breakReminderMinutes = readBreakReminderMinutes(o);
    readRules(o, i);
    if (auto a = Account::fromJson(readObject(o[u"contact_account"]))) {
        i.contactAccount = std::move(a.value());
    }
    return i;
}

}  // namespace aloha::models

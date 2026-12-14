// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/models/Enums.h"

#include <QHash>

namespace aloha::models {
namespace {

template <typename E>
E lookup(const QHash<QString, E>& table, const QString& key, E fallback)
{
    return table.value(key.toLower(), fallback);
}

}  // namespace

Visibility visibilityFromString(const QString& s)
{
    static const QHash<QString, Visibility> table{
        {QStringLiteral("public"), Visibility::Public},
        {QStringLiteral("unlisted"), Visibility::Unlisted},
        {QStringLiteral("private"), Visibility::Private},
        {QStringLiteral("direct"), Visibility::Direct},
    };
    return lookup(table, s, Visibility::Unknown);
}

QString visibilityToString(Visibility v)
{
    switch (v) {
    case Visibility::Public:   return QStringLiteral("public");
    case Visibility::Unlisted: return QStringLiteral("unlisted");
    case Visibility::Private:  return QStringLiteral("private");
    case Visibility::Direct:   return QStringLiteral("direct");
    case Visibility::Unknown:  return QStringLiteral("unknown");
    }
    return QStringLiteral("unknown");
}

NotificationKind notificationKindFromString(const QString& s)
{
    static const QHash<QString, NotificationKind> table{
        {QStringLiteral("mention"), NotificationKind::Mention},
        {QStringLiteral("status"), NotificationKind::Status},
        {QStringLiteral("reblog"), NotificationKind::Reblog},
        {QStringLiteral("follow"), NotificationKind::Follow},
        {QStringLiteral("follow_request"), NotificationKind::FollowRequest},
        {QStringLiteral("favourite"), NotificationKind::Favourite},
        {QStringLiteral("poll"), NotificationKind::Poll},
        {QStringLiteral("update"), NotificationKind::Update},
        {QStringLiteral("admin.sign_up"), NotificationKind::AdminSignUp},
        {QStringLiteral("admin.report"), NotificationKind::AdminReport},
        {QStringLiteral("severed_relationships"), NotificationKind::SeveredRelationships},
        {QStringLiteral("moderation_warning"), NotificationKind::ModerationWarning},
    };
    return lookup(table, s, NotificationKind::Unknown);
}

QString notificationKindToString(NotificationKind k)
{
    switch (k) {
    case NotificationKind::Mention:              return QStringLiteral("mention");
    case NotificationKind::Status:               return QStringLiteral("status");
    case NotificationKind::Reblog:               return QStringLiteral("reblog");
    case NotificationKind::Follow:               return QStringLiteral("follow");
    case NotificationKind::FollowRequest:        return QStringLiteral("follow_request");
    case NotificationKind::Favourite:            return QStringLiteral("favourite");
    case NotificationKind::Poll:                 return QStringLiteral("poll");
    case NotificationKind::Update:               return QStringLiteral("update");
    case NotificationKind::AdminSignUp:          return QStringLiteral("admin.sign_up");
    case NotificationKind::AdminReport:          return QStringLiteral("admin.report");
    case NotificationKind::SeveredRelationships: return QStringLiteral("severed_relationships");
    case NotificationKind::ModerationWarning:    return QStringLiteral("moderation_warning");
    case NotificationKind::Unknown:              return QStringLiteral("unknown");
    }
    return QStringLiteral("unknown");
}

AttachmentKind attachmentKindFromString(const QString& s)
{
    static const QHash<QString, AttachmentKind> table{
        {QStringLiteral("image"), AttachmentKind::Image},
        {QStringLiteral("gifv"), AttachmentKind::Gifv},
        {QStringLiteral("video"), AttachmentKind::Video},
        {QStringLiteral("audio"), AttachmentKind::Audio},
    };
    return lookup(table, s, AttachmentKind::Unknown);
}

QString attachmentKindToString(AttachmentKind k)
{
    switch (k) {
    case AttachmentKind::Image:   return QStringLiteral("image");
    case AttachmentKind::Gifv:    return QStringLiteral("gifv");
    case AttachmentKind::Video:   return QStringLiteral("video");
    case AttachmentKind::Audio:   return QStringLiteral("audio");
    case AttachmentKind::Unknown: return QStringLiteral("unknown");
    }
    return QStringLiteral("unknown");
}

ContentKind contentKindFromString(const QString& s)
{
    static const QHash<QString, ContentKind> table{
        {QStringLiteral("text"), ContentKind::Text},
        {QStringLiteral("photo"), ContentKind::Photo},
        {QStringLiteral("video"), ContentKind::Video},
        {QStringLiteral("short"), ContentKind::Short},
        {QStringLiteral("audio"), ContentKind::Audio},
        {QStringLiteral("news"), ContentKind::News},
    };
    return lookup(table, s, ContentKind::Text);
}

QString contentKindToString(ContentKind k)
{
    switch (k) {
    case ContentKind::Text:  return QStringLiteral("text");
    case ContentKind::Photo: return QStringLiteral("photo");
    case ContentKind::Video: return QStringLiteral("video");
    case ContentKind::Short: return QStringLiteral("short");
    case ContentKind::Audio: return QStringLiteral("audio");
    case ContentKind::News:  return QStringLiteral("news");
    }
    return QStringLiteral("text");
}

FilterAction filterActionFromString(const QString& s)
{
    static const QHash<QString, FilterAction> table{
        {QStringLiteral("warn"), FilterAction::Warn},
        {QStringLiteral("hide"), FilterAction::Hide},
    };
    return lookup(table, s, FilterAction::Unknown);
}

QString filterActionToString(FilterAction a)
{
    switch (a) {
    case FilterAction::Warn:    return QStringLiteral("warn");
    case FilterAction::Hide:    return QStringLiteral("hide");
    case FilterAction::Unknown: return QStringLiteral("unknown");
    }
    return QStringLiteral("unknown");
}

FilterContext filterContextFromString(const QString& s)
{
    static const QHash<QString, FilterContext> table{
        {QStringLiteral("home"), FilterContext::HomeTimeline},
        {QStringLiteral("notifications"), FilterContext::Notifications},
        {QStringLiteral("public"), FilterContext::PublicTimelines},
        {QStringLiteral("thread"), FilterContext::Thread},
        {QStringLiteral("account"), FilterContext::Profile},
    };
    return lookup(table, s, FilterContext::Unknown);
}

QString filterContextToString(FilterContext c)
{
    switch (c) {
    case FilterContext::HomeTimeline:    return QStringLiteral("home");
    case FilterContext::Notifications:   return QStringLiteral("notifications");
    case FilterContext::PublicTimelines: return QStringLiteral("public");
    case FilterContext::Thread:          return QStringLiteral("thread");
    case FilterContext::Profile:         return QStringLiteral("account");
    case FilterContext::Unknown:         return QStringLiteral("unknown");
    }
    return QStringLiteral("unknown");
}

QString feedModeToString(FeedMode m)
{
    switch (m) {
    case FeedMode::Home:   return QStringLiteral("home");
    case FeedMode::Photos: return QStringLiteral("photos");
    case FeedMode::Video:  return QStringLiteral("video");
    case FeedMode::Shorts: return QStringLiteral("shorts");
    case FeedMode::News:   return QStringLiteral("news");
    case FeedMode::Audio:  return QStringLiteral("audio");
    }
    return QStringLiteral("home");
}

FeedMode feedModeFromString(const QString& s)
{
    static const QHash<QString, FeedMode> table{
        {QStringLiteral("home"), FeedMode::Home},
        {QStringLiteral("photos"), FeedMode::Photos},
        {QStringLiteral("video"), FeedMode::Video},
        {QStringLiteral("shorts"), FeedMode::Shorts},
        {QStringLiteral("news"), FeedMode::News},
        {QStringLiteral("audio"), FeedMode::Audio},
    };
    return lookup(table, s, FeedMode::Home);
}

}  // namespace aloha::models

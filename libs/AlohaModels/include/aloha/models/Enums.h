// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 04 §2 rule 3 — unknown enum cases decode to an Unknown variant holding the
// raw string, never an error. A notification kind the app does not know
// renders as a generic row; it never crashes and never disappears silently.

#include <QMetaType>
#include <QString>

namespace aloha::models {

enum class Visibility { Public, Unlisted, Private, Direct, Unknown };

enum class NotificationKind {
    Mention, Status, Reblog, Follow, FollowRequest, Favourite, Poll, Update,
    AdminSignUp, AdminReport, SeveredRelationships, ModerationWarning,
    Unknown
};

enum class AttachmentKind { Image, Gifv, Video, Audio, Unknown };

/// 00 §7 — named FeedMode rather than ContentMode, matching the Apple app,
/// where ContentMode collided with SwiftUI's.
enum class FeedMode { Home, Photos, Video, Shorts, News, Audio };

/// 06 §4 — the classification a status carries in the store.
enum class ContentKind { Text, Photo, Video, Short, Audio, News };

enum class FilterAction { Warn, Hide, Unknown };

enum class FilterContext {
    HomeTimeline, Notifications, PublicTimelines, Thread, Profile, Unknown
};

enum class TimelineSource { Home, Local, Federated, List, Tag, Account };

// Each pair round-trips: parse(serialise(x)) == x for every known case, and an
// unknown string survives in the …Raw companion rather than being discarded.

Visibility       visibilityFromString(const QString&);
QString          visibilityToString(Visibility);
NotificationKind notificationKindFromString(const QString&);
QString          notificationKindToString(NotificationKind);
AttachmentKind   attachmentKindFromString(const QString&);
QString          attachmentKindToString(AttachmentKind);
ContentKind      contentKindFromString(const QString&);
QString          contentKindToString(ContentKind);
FilterAction     filterActionFromString(const QString&);
QString          filterActionToString(FilterAction);
FilterContext    filterContextFromString(const QString&);
QString          filterContextToString(FilterContext);
QString          feedModeToString(FeedMode);
FeedMode         feedModeFromString(const QString&);

}  // namespace aloha::models

Q_DECLARE_METATYPE(aloha::models::Visibility)
Q_DECLARE_METATYPE(aloha::models::NotificationKind)
Q_DECLARE_METATYPE(aloha::models::AttachmentKind)
Q_DECLARE_METATYPE(aloha::models::FeedMode)
Q_DECLARE_METATYPE(aloha::models::ContentKind)

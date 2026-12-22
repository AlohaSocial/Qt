// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/network/SocialEndpoints.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QUrl>
#include <QUuid>

namespace aloha::network::social {
namespace {

using Method = Endpoint::Method;

/// An export is put together while the request waits, pictures and all.
constexpr int kExportTimeoutMs = 10 * 60 * 1000;
/// Counting statistics afresh walks up to 2,000 posts.
constexpr int kCountingTimeoutMs = 2 * 60 * 1000;

/// A server checks the archive it was sent before it answers.
constexpr int kUploadTimeoutMs = 10 * 60 * 1000;

Endpoint route(Method method, const QString& path)
{
    Endpoint e;
    e.method = method;
    e.path = path;
    e.scope = method == Method::Get ? QStringLiteral("read") : QStringLiteral("write");
    return e;
}

/// A route that takes the Nextcloud login and refuses the Social token.
Endpoint login(Method method, const QString& path)
{
    Endpoint e = route(method, path);
    e.auth = Endpoint::Auth::NextcloudLogin;
    return e;
}

Endpoint withBody(Endpoint e, const QJsonObject& body)
{
    e.withJsonBody(body);
    return e;
}

/// One file as the multipart part `file`. The boundary is random, so nothing in
/// the file can carry it.
Endpoint withFile(Endpoint e, const QByteArray& content, const QString& name)
{
    const QByteArray boundary = "AlohaBoundary" + QUuid::createUuid().toByteArray(QUuid::Id128);
    QString safe = name;
    safe.removeIf([](QChar c) { return c == u'"' || c == u'\r' || c == u'\n' || c == u'\\'; });
    e.body.reserve(content.size() + 256);
    e.body += "--" + boundary + "\r\nContent-Disposition: form-data; name=\"file\"; filename=\"" + safe.toUtf8()
            + "\"\r\nContent-Type: application/octet-stream\r\n\r\n";
    e.body += content;
    e.body += "\r\n--" + boundary + "--\r\n";
    e.contentType = "multipart/form-data; boundary=" + boundary;
    e.timeoutMs = kUploadTimeoutMs;
    return e;
}

/// A value in a path: an id, a tag, a slug.
QString segment(const QString& value)
{
    return QString::fromLatin1(QUrl::toPercentEncoding(value));
}

}  // namespace

// -- For you ----------------------------------------------------------------------

Endpoint interests() { return route(Method::Get, QStringLiteral("api/v1/interests")); }

Endpoint resetInterests() { return route(Method::Post, QStringLiteral("api/v1/interests/reset")); }

Endpoint setInterestSettings(const QVariantMap& changes)
{
    return withBody(route(Method::Put, QStringLiteral("api/v1/interests/settings")),
                    QJsonObject::fromVariantMap(changes));
}

Endpoint interestSignals(const QJsonArray& events)
{
    return withBody(route(Method::Post, QStringLiteral("api/v1/interests/signals")),
                    {{QStringLiteral("events"), events}});
}

Endpoint lessLikeThis(const QString& statusId)
{
    return route(Method::Post, QStringLiteral("api/v1/interests/less/") + segment(statusId));
}

Endpoint undoLessLikeThis(const QString& statusId)
{
    return route(Method::Delete, QStringLiteral("api/v1/interests/less/") + segment(statusId));
}

// -- Bluesky ----------------------------------------------------------------------

Endpoint blueskyIdentity() { return login(Method::Get, QStringLiteral("api/v1/social/bluesky/identity")); }

Endpoint setBlueskyActive(bool active)
{
    return withBody(login(Method::Post, QStringLiteral("api/v1/social/bluesky/state")),
                    {{QStringLiteral("active"), active}});
}

Endpoint setBlueskyPublishBlocks(bool publish)
{
    return withBody(login(Method::Post, QStringLiteral("api/v1/social/bluesky/publish-blocks")),
                    {{QStringLiteral("publish"), publish}});
}

Endpoint setBlueskyHandle(const QString& handle, const QString& password)
{
    Endpoint e = withBody(login(Method::Post, QStringLiteral("api/v1/social/bluesky/handle")),
                          {{QStringLiteral("handle"), handle}});
    e.password = password;
    return e;
}

Endpoint removeBlueskyHandle() { return login(Method::Delete, QStringLiteral("api/v1/social/bluesky/handle")); }

Endpoint blueskyFollowFrom(const QString& account)
{
    return withBody(login(Method::Post, QStringLiteral("api/v1/social/bluesky/follow-from")),
                    {{QStringLiteral("account"), account}});
}

Endpoint blueskyFeeds() { return login(Method::Get, QStringLiteral("api/v1/social/bluesky/feeds")); }

Endpoint blueskySuggestedFeeds()
{
    return login(Method::Get, QStringLiteral("api/v1/social/bluesky/feeds/suggested"));
}

Endpoint saveBlueskyFeed(const QString& feed)
{
    return withBody(login(Method::Post, QStringLiteral("api/v1/social/bluesky/feeds")),
                    {{QStringLiteral("feed"), feed}});
}

Endpoint removeBlueskyFeed(const QString& uri)
{
    Endpoint e = login(Method::Delete, QStringLiteral("api/v1/social/bluesky/feeds"));
    e.withQuery(QStringLiteral("uri"), uri);
    return e;
}

Endpoint blueskyTimeline(const QString& feed)
{
    Endpoint e = login(Method::Get, QStringLiteral("api/v1/timelines/bluesky"));
    e.withQuery(QStringLiteral("feed"), feed);
    e.paging = Endpoint::Paging::MaxId;
    return e;
}

Endpoint blueskyStarterPack(const QString& pack)
{
    Endpoint e = login(Method::Get, QStringLiteral("api/v1/social/bluesky/starter-pack"));
    e.withQuery(QStringLiteral("pack"), pack);
    return e;
}

Endpoint followBlueskyStarterPack(const QString& pack, const QStringList& dids, bool feeds)
{
    return withBody(login(Method::Post, QStringLiteral("api/v1/social/bluesky/starter-pack/follow")),
                    {{QStringLiteral("pack"), pack},
                     {QStringLiteral("dids"), QJsonArray::fromStringList(dids)},
                     {QStringLiteral("feeds"), feeds}});
}

Endpoint blueskyTrends() { return login(Method::Get, QStringLiteral("api/v1/social/bluesky/trends")); }

Endpoint blueskySuggestions() { return login(Method::Get, QStringLiteral("api/v1/social/bluesky/suggestions")); }

// -- Discover -----------------------------------------------------------------------------

Endpoint popularMedia(const QString& kind, int offset)
{
    Endpoint e = route(Method::Get, QStringLiteral("api/v2/discover/posts"));
    e.withQuery(QStringLiteral("media"), kind);
    e.withQuery(QStringLiteral("limit"), QStringLiteral("30"));
    e.withQueryIf(offset > 0, QStringLiteral("offset"), QString::number(offset));
    return e;
}

Endpoint starterPacks() { return route(Method::Get, QStringLiteral("api/v1/starter_packs")); }

Endpoint starterPack(const QString& slug)
{
    return route(Method::Get, QStringLiteral("api/v1/starter_packs/") + segment(slug));
}

Endpoint followStarterPack(const QString& slug)
{
    Endpoint e = route(Method::Post, QStringLiteral("api/v1/starter_packs/%1/follow").arg(segment(slug)));
    // Members the server does not know yet are fetched while it waits.
    e.timeoutMs = kCountingTimeoutMs;
    return e;
}

// -- The top of one's profile ------------------------------------------------------------

Endpoint featuredTags() { return route(Method::Get, QStringLiteral("api/v1/featured_tags")); }

Endpoint featureTag(const QString& name)
{
    return withBody(route(Method::Post, QStringLiteral("api/v1/featured_tags")), {{QStringLiteral("name"), name}});
}

Endpoint unfeatureTag(const QString& id)
{
    return route(Method::Delete, QStringLiteral("api/v1/featured_tags/") + segment(id));
}

Endpoint featuredTagSuggestions() { return route(Method::Get, QStringLiteral("api/v1/featured_tags/suggestions")); }

// -- Collections ---------------------------------------------------------------------------

Endpoint collectionsOf(const QString& accountId)
{
    return route(Method::Get, QStringLiteral("api/v1/accounts/%1/collections").arg(segment(accountId)));
}

Endpoint collectionItems(const QString& id)
{
    Endpoint e = route(Method::Get, QStringLiteral("api/v1/collections/%1/items").arg(segment(id)));
    e.paging = Endpoint::Paging::Offset;
    return e;
}

// -- Bringing things here -----------------------------------------------------------------

Endpoint importFile(const QString& kind, const QByteArray& content, const QString& name, bool fetchMedia)
{
    const QString last = kind == QLatin1String("archive") ? QStringLiteral("import") : kind;
    Endpoint e = withFile(route(Method::Post, QStringLiteral("api/v1/migration/") + segment(last)), content, name);
    // The server fetches the pictures of the posts unless told not to.
    e.withQueryIf(kind == QLatin1String("posts") && !fetchMedia, QStringLiteral("fetch_media"), QStringLiteral("0"));
    return e;
}

Endpoint importVideo(const QString& url, bool fetchMedia)
{
    Endpoint e = withBody(route(Method::Post, QStringLiteral("api/v1/migration/video")),
                          {{QStringLiteral("url"), url},
                           {QStringLiteral("fetch_media"), fetchMedia ? QStringLiteral("1") : QStringLiteral("0")}});
    e.timeoutMs = kUploadTimeoutMs;   // it fetches the film while it waits
    return e;
}

Endpoint imports() { return route(Method::Get, QStringLiteral("api/v1/migration/imports")); }

Endpoint dismissImport(const QString& id)
{
    return route(Method::Delete, QStringLiteral("api/v1/migration/imports/") + segment(id));
}

// -- Moving --------------------------------------------------------------------------------

Endpoint inspectOldAccount(const QString& handle)
{
    Endpoint e = withBody(route(Method::Post, QStringLiteral("api/v1/migration/move-in/inspect")),
                          {{QStringLiteral("handle"), handle}});
    e.timeoutMs = kCountingTimeoutMs;   // it asks the other server
    return e;
}

Endpoint moveIn(const QString& handle, bool follows, bool posts, bool fetchMedia)
{
    const auto flag = [](bool on) { return on ? QStringLiteral("1") : QStringLiteral("0"); };
    Endpoint e = withBody(route(Method::Post, QStringLiteral("api/v1/migration/move-in")),
                          {{QStringLiteral("handle"), handle},
                           {QStringLiteral("follows"), flag(follows)},
                           {QStringLiteral("posts"), flag(posts)},
                           {QStringLiteral("fetch_media"), flag(fetchMedia)}});
    e.timeoutMs = kCountingTimeoutMs;
    return e;
}

Endpoint finishMoveIn(const QString& handle)
{
    Endpoint e = withBody(route(Method::Post, QStringLiteral("api/v1/migration/move-in/finish")),
                          {{QStringLiteral("handle"), handle}});
    e.timeoutMs = kCountingTimeoutMs;
    return e;
}

Endpoint finishMoveInStatus() { return route(Method::Get, QStringLiteral("api/v1/migration/move-in/finish")); }

Endpoint moveStatus() { return login(Method::Get, QStringLiteral("api/v1/migration/move")); }

Endpoint moveAway(const QString& target, const QString& confirm, const QString& bluesky, const QString& password)
{
    Endpoint e = withBody(login(Method::Post, QStringLiteral("api/v1/migration/move")),
                          {{QStringLiteral("target"), target},
                           {QStringLiteral("confirm"), confirm},
                           {QStringLiteral("bluesky"), bluesky}});
    e.password = password;
    e.timeoutMs = kCountingTimeoutMs;
    return e;
}

Endpoint undoMove(const QString& password)
{
    Endpoint e = login(Method::Delete, QStringLiteral("api/v1/migration/move"));
    e.password = password;
    return e;
}

Endpoint aliases() { return login(Method::Get, QStringLiteral("api/v1/migration/aliases")); }

Endpoint addAlias(const QString& alias)
{
    return withBody(login(Method::Post, QStringLiteral("api/v1/migration/aliases")), {{QStringLiteral("alias"), alias}});
}

Endpoint removeAlias(const QString& alias)
{
    Endpoint e = login(Method::Delete, QStringLiteral("api/v1/migration/aliases"));
    e.withQuery(QStringLiteral("alias"), alias);
    return e;
}

Endpoint peopleInArchive(const QByteArray& content, const QString& name)
{
    return withFile(login(Method::Post, QStringLiteral("api/v1/migration/people")), content, name);
}

Endpoint findPeople(const QStringList& handles)
{
    Endpoint e = withBody(login(Method::Post, QStringLiteral("api/v1/migration/people/find")),
                          {{QStringLiteral("handles"), QJsonArray::fromStringList(handles)}});
    e.timeoutMs = kCountingTimeoutMs;   // each is a question to another server
    return e;
}

Endpoint announcement() { return login(Method::Get, QStringLiteral("api/v1/migration/announcement")); }

Endpoint deleteAccount(const QString& confirm)
{
    Endpoint e = withBody(login(Method::Post, QStringLiteral("api/v1/account/delete")), {{QStringLiteral("confirm"), confirm}});
    e.timeoutMs = kCountingTimeoutMs;
    return e;
}

// -- About one post --------------------------------------------------------------------

Endpoint placeTimeline(const QString& placeId)
{
    Endpoint e = route(Method::Get, QStringLiteral("api/v1/places/%1/statuses").arg(segment(placeId)));
    e.paging = Endpoint::Paging::MaxId;
    return e;
}

Endpoint tagPeople(const QString& statusId, const QStringList& accounts)
{
    return withBody(route(Method::Post, QStringLiteral("api/v1.1/compose/tag")),
                    {{QStringLiteral("status_id"), statusId},
                     {QStringLiteral("accounts"), QJsonArray::fromStringList(accounts)}});
}

Endpoint takeMyNameOff(const QString& statusId)
{
    return withBody(route(Method::Post, QStringLiteral("api/v1.1/compose/tag/untagme")),
                    {{QStringLiteral("status_id"), statusId}});
}

Endpoint setReplyHidden(const QString& statusId, bool hidden)
{
    return route(Method::Post, QStringLiteral("api/v1/statuses/%1/%2")
                                   .arg(segment(statusId), hidden ? QStringLiteral("hide_reply")
                                                                  : QStringLiteral("unhide_reply")));
}

Endpoint setInteractionPolicy(const QString& statusId, const QString& field, const QString& value)
{
    return withBody(route(Method::Put, QStringLiteral("api/v1/statuses/%1/interaction_policy").arg(segment(statusId))),
                    {{field, value}});
}

// -- Held posts, calendar ------------------------------------------------------------

Endpoint heldPosts() { return login(Method::Get, QStringLiteral("api/v1/review")); }

Endpoint withdrawHeldPost(const QString& id)
{
    return login(Method::Delete, QStringLiteral("api/v1/review/") + segment(id));
}

Endpoint importEvent(const QString& statusId)
{
    return login(Method::Post, QStringLiteral("api/v1/statuses/%1/calendar/import").arg(segment(statusId)));
}

// -- Switches --------------------------------------------------------------------------

Endpoint aiContent() { return route(Method::Get, QStringLiteral("api/v1/social/ai_content")); }

Endpoint setHideAiContent(bool hide)
{
    return withBody(route(Method::Patch, QStringLiteral("api/v1/social/ai_content")),
                    {{QStringLiteral("hide"), hide}});
}

Endpoint filesComments() { return route(Method::Get, QStringLiteral("api/v1/social/files_comments")); }

Endpoint setFilesComments(bool enabled)
{
    return withBody(route(Method::Patch, QStringLiteral("api/v1/social/files_comments")),
                    {{QStringLiteral("enabled"), enabled}});
}

Endpoint directMessages() { return route(Method::Get, QStringLiteral("api/v1/social/direct_messages")); }

Endpoint setDirectMessages(const QString& from)
{
    return withBody(route(Method::Patch, QStringLiteral("api/v1/social/direct_messages")),
                    {{QStringLiteral("from"), from}});
}

Endpoint notificationDelivery()
{
    return route(Method::Get, QStringLiteral("api/v1/social/notification_delivery"));
}

Endpoint setNotificationDelivery(const QVariantMap& changes)
{
    return withBody(route(Method::Patch, QStringLiteral("api/v1/social/notification_delivery")),
                    QJsonObject::fromVariantMap(changes));
}

Endpoint allowedSenders() { return route(Method::Get, QStringLiteral("api/v1/social/notifications/allowed")); }

Endpoint stopAllowing(const QString& accountId)
{
    return route(Method::Delete, QStringLiteral("api/v1/social/notifications/allowed/") + segment(accountId));
}

// -- Apps, channels -----------------------------------------------------------------------

Endpoint authorizedApps() { return route(Method::Get, QStringLiteral("api/v1/authorized_apps")); }

Endpoint revokeApp(const QString& id)
{
    return login(Method::Delete, QStringLiteral("api/v1/authorized_apps/") + segment(id));
}

Endpoint channels() { return route(Method::Get, QStringLiteral("api/v1/channels")); }

Endpoint createChannel(const QString& handle, const QString& name, const QString& description)
{
    return withBody(route(Method::Post, QStringLiteral("api/v1/channels")),
                    {{QStringLiteral("handle"), handle},
                     {QStringLiteral("name"), name},
                     {QStringLiteral("description"), description}});
}

Endpoint updateChannel(const QString& id, const QString& name, const QString& description)
{
    return withBody(route(Method::Put, QStringLiteral("api/v1/channels/") + segment(id)),
                    {{QStringLiteral("name"), name}, {QStringLiteral("description"), description}});
}

// -- Your data out ---------------------------------------------------------------------------

Endpoint exportAccount()
{
    Endpoint e = route(Method::Get, QStringLiteral("api/v1/migration/export"));
    e.timeoutMs = kExportTimeoutMs;
    return e;
}

Endpoint writeArchive()
{
    Endpoint e = route(Method::Post, QStringLiteral("api/v1/migration/archive"));
    e.timeoutMs = kExportTimeoutMs;
    return e;
}

Endpoint archiveState() { return route(Method::Get, QStringLiteral("api/v1/migration/archive")); }

Endpoint exportList(const QString& kind)
{
    Endpoint e = route(Method::Get, QStringLiteral("api/v1/migration/export/") + segment(kind));
    e.timeoutMs = kExportTimeoutMs;
    return e;
}

// -- Looking back ------------------------------------------------------------------------------

Endpoint delivery(const QString& statusId)
{
    return route(Method::Get, QStringLiteral("api/v1/statuses/%1/delivery").arg(segment(statusId)));
}

Endpoint statistics(int days, bool fresh)
{
    Endpoint e = route(Method::Get, QStringLiteral("api/v1/statistics"));
    e.withQuery(QStringLiteral("days"), QString::number(days));
    e.withQueryIf(fresh, QStringLiteral("fresh"), QStringLiteral("true"));
    e.timeoutMs = kCountingTimeoutMs;
    return e;
}

Endpoint exportStatistics(int days)
{
    Endpoint e = route(Method::Get, QStringLiteral("api/v1/statistics/export"));
    e.withQuery(QStringLiteral("days"), QString::number(days));
    e.withQuery(QStringLiteral("format"), QStringLiteral("csv"));
    e.timeoutMs = kCountingTimeoutMs;
    return e;
}

Endpoint annualReports()
{
    Endpoint e = route(Method::Get, QStringLiteral("api/v1/annual_reports"));
    e.timeoutMs = kCountingTimeoutMs;
    return e;
}

Endpoint markAnnualReportRead(int year)
{
    return route(Method::Post, QStringLiteral("api/v1/annual_reports/%1/read").arg(year));
}

Endpoint onThisDay() { return route(Method::Get, QStringLiteral("api/v1/memories/on_this_day")); }

Endpoint recap() { return route(Method::Get, QStringLiteral("api/v1/memories/recap")); }

Endpoint setRecap(bool enabled)
{
    return withBody(route(Method::Post, QStringLiteral("api/v1/memories/recap")),
                    {{QStringLiteral("enabled"), enabled}});
}

}  // namespace aloha::network::social

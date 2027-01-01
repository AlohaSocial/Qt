// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/network/Endpoint.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUuid>

namespace aloha::network {
namespace {

const auto kRead   = QStringLiteral("read");
const auto kWrite  = QStringLiteral("write");
const auto kFollow = QStringLiteral("follow");

Endpoint get(QString path, QString scope = kRead)
{
    Endpoint e;
    e.method = Endpoint::Method::Get;
    e.path   = std::move(path);
    e.scope  = std::move(scope);
    return e;
}

Endpoint post(QString path, QString scope = kWrite)
{
    Endpoint e;
    e.method = Endpoint::Method::Post;
    e.path   = std::move(path);
    e.scope  = std::move(scope);
    return e;
}

Endpoint put(QString path, QString scope = kWrite)
{
    Endpoint e;
    e.method = Endpoint::Method::Put;
    e.path   = std::move(path);
    e.scope  = std::move(scope);
    return e;
}

Endpoint del(QString path, QString scope = kWrite)
{
    Endpoint e;
    e.method = Endpoint::Method::Delete;
    e.path   = std::move(path);
    e.scope  = std::move(scope);
    return e;
}

void applyNarrowing(Endpoint& e, Endpoint::timelines::Narrowing n)
{
    e.withQueryIf(n.onlyMedia, QStringLiteral("only_media"), QStringLiteral("true"));
    e.withQueryIf(n.onlyVideo, QStringLiteral("only_video"), QStringLiteral("true"));
    e.withQueryIf(n.onlyShort, QStringLiteral("only_short"), QStringLiteral("true"));
    e.withQueryIf(n.onlyNews,  QStringLiteral("only_news"),  QStringLiteral("true"));
}

QString boolText(bool v)
{
    return v ? QStringLiteral("true") : QStringLiteral("false");
}

}  // namespace

namespace {

/// Qt leaves a '+' in a query as it is, and a server reads it as a space:
/// "C++" was searched for as "C  ". A '+' in here always stands for itself,
/// a space having become %20.
QString encoded(const QUrlQuery& query)
{
    return query.toString(QUrl::FullyEncoded).replace(u'+', QLatin1String("%2B"));
}

}  // namespace

QUrl Endpoint::resolve(const QUrl& apiBase) const
{
    // The base always ends in '/', and the path never begins with one, so
    // resolved() concatenates rather than replacing. 03 §2 stores the base
    // that way for exactly this reason.
    QUrl url = apiBase.resolved(QUrl(path));
    if (!query.isEmpty()) {
        url.setQuery(encoded(query), QUrl::StrictMode);
    }
    return url;
}

QByteArray Endpoint::methodName() const
{
    switch (method) {
    case Method::Get:    return QByteArrayLiteral("GET");
    case Method::Post:   return QByteArrayLiteral("POST");
    case Method::Put:    return QByteArrayLiteral("PUT");
    case Method::Patch:  return QByteArrayLiteral("PATCH");
    case Method::Delete: return QByteArrayLiteral("DELETE");
    }
    return QByteArrayLiteral("GET");
}

Endpoint& Endpoint::withQuery(const QString& key, const QString& value)
{
    query.addQueryItem(key, value);
    return *this;
}

Endpoint& Endpoint::withQueryIf(bool condition, const QString& key, const QString& value)
{
    if (condition) {
        query.addQueryItem(key, value);
    }
    return *this;
}

Endpoint& Endpoint::withJsonBody(const QJsonObject& object)
{
    body = QJsonDocument(object).toJson(QJsonDocument::Compact);
    contentType = QByteArrayLiteral("application/json");
    return *this;
}

Endpoint& Endpoint::withFormBody(const QUrlQuery& form)
{
    body = encoded(form).toUtf8();
    contentType = QByteArrayLiteral("application/x-www-form-urlencoded");
    return *this;
}

Endpoint& Endpoint::paged(int limit, const QString& maxId, const QString& minId,
                          const QString& sinceId)
{
    // 02 §4 — default 20, cap 50. Asking for more is silently clamped by the
    // server, so clamp here and keep the request honest.
    withQuery(QStringLiteral("limit"), QString::number(std::clamp(limit, 1, 50)));
    withQueryIf(!maxId.isEmpty(),   QStringLiteral("max_id"),   maxId);
    withQueryIf(!minId.isEmpty(),   QStringLiteral("min_id"),   minId);
    withQueryIf(!sinceId.isEmpty(), QStringLiteral("since_id"), sinceId);
    return *this;
}

// ---- Timelines -----------------------------------------------------------

Endpoint Endpoint::timelines::home(Narrowing n)
{
    Endpoint e = get(QStringLiteral("api/v1/timelines/home"));
    applyNarrowing(e, n);
    return e;
}

Endpoint Endpoint::timelines::interests(Narrowing n)
{
    Endpoint e = get(QStringLiteral("api/v1/timelines/interests"));
    applyNarrowing(e, n);
    return e;
}

Endpoint Endpoint::timelines::pub(bool local, Narrowing n)
{
    Endpoint e = get(QStringLiteral("api/v1/timelines/public"));
    e.withQueryIf(local, QStringLiteral("local"), QStringLiteral("true"));
    applyNarrowing(e, n);
    return e;
}

Endpoint Endpoint::timelines::tag(const QString& name, Narrowing n)
{
    Endpoint e = get(QStringLiteral("api/v1/timelines/tag/%1").arg(name));
    applyNarrowing(e, n);
    return e;
}

Endpoint Endpoint::timelines::list(const QString& listId, Narrowing n)
{
    Endpoint e = get(QStringLiteral("api/v1/timelines/list/%1").arg(listId),
                     QStringLiteral("read:lists"));
    applyNarrowing(e, n);
    return e;
}

// ---- Statuses ------------------------------------------------------------

Endpoint Endpoint::statuses::fetch(const QString& id)
{
    return get(QStringLiteral("api/v1/statuses/%1").arg(id));
}

Endpoint Endpoint::statuses::context(const QString& id, bool withHidden)
{
    Endpoint e = get(QStringLiteral("api/v1/statuses/%1/context").arg(id));
    if (withHidden) {
        e.withQuery(QStringLiteral("with_hidden"), QStringLiteral("true"));
    }
    return e;
}

Endpoint Endpoint::statuses::source(const QString& id)
{
    // 07 §8 — edit mode reads the original plain text, never the rendered HTML.
    return get(QStringLiteral("api/v1/statuses/%1/source").arg(id));
}

Endpoint Endpoint::statuses::history(const QString& id)
{
    return get(QStringLiteral("api/v1/statuses/%1/history").arg(id));
}

Endpoint Endpoint::statuses::create(const QJsonObject& payload,
                                    const QString& idempotencyKey)
{
    Endpoint e = post(QStringLiteral("api/v1/statuses"));
    e.withJsonBody(payload);
    // 07 §5 — this is what makes retry-on-timeout safe, and it is not
    // optional. Carried as a header; see ApiClient.
    e.withQuery(QStringLiteral("__idempotency"), idempotencyKey);
    return e;
}

Endpoint Endpoint::statuses::edit(const QString& id, const QJsonObject& payload)
{
    Endpoint e;
    e.method = Method::Put;
    e.path   = QStringLiteral("api/v1/statuses/%1").arg(id);
    e.scope  = kWrite;
    e.withJsonBody(payload);
    return e;
}

Endpoint Endpoint::statuses::remove(const QString& id)
{
    return del(QStringLiteral("api/v1/statuses/%1").arg(id));
}

Endpoint Endpoint::statuses::redraft(const QString& id)
{
    Endpoint e = del(QStringLiteral("api/v1/statuses/%1").arg(id));
    e.withQuery(QStringLiteral("delete_media"), QStringLiteral("false"));
    return e;
}

Endpoint Endpoint::statuses::favourite(const QString& id, bool on)
{
    return post(QStringLiteral("api/v1/statuses/%1/%2")
                    .arg(id, on ? QStringLiteral("favourite")
                                : QStringLiteral("unfavourite")));
}

Endpoint Endpoint::statuses::reblog(const QString& id, bool on)
{
    return post(QStringLiteral("api/v1/statuses/%1/%2")
                    .arg(id, on ? QStringLiteral("reblog")
                                : QStringLiteral("unreblog")));
}

Endpoint Endpoint::statuses::bookmark(const QString& id, bool on)
{
    return post(QStringLiteral("api/v1/statuses/%1/%2")
                    .arg(id, on ? QStringLiteral("bookmark")
                                : QStringLiteral("unbookmark")));
}

Endpoint Endpoint::statuses::pin(const QString& id, bool on)
{
    return post(QStringLiteral("api/v1/statuses/%1/%2")
                    .arg(id, on ? QStringLiteral("pin") : QStringLiteral("unpin")));
}

Endpoint Endpoint::statuses::muteConversation(const QString& id, bool on)
{
    return post(QStringLiteral("api/v1/statuses/%1/%2")
                    .arg(id, on ? QStringLiteral("mute") : QStringLiteral("unmute")));
}

Endpoint Endpoint::statuses::translate(const QString& id, const QString& targetLanguage)
{
    Endpoint e = post(QStringLiteral("api/v1/statuses/%1/translate").arg(id));
    QUrlQuery form;
    form.addQueryItem(QStringLiteral("lang"), targetLanguage);
    e.withFormBody(form);
    return e;
}

// ---- Nextcloud status extras ---------------------------------------------

Endpoint Endpoint::statusExtras::reportWatched(const QString& id, double position,
                                               double duration)
{
    Endpoint e = post(QStringLiteral("api/v1/statuses/%1/watched").arg(id));
    QUrlQuery form;
    form.addQueryItem(QStringLiteral("position"), QString::number(position, 'f', 2));
    form.addQueryItem(QStringLiteral("duration"), QString::number(duration, 'f', 2));
    e.withFormBody(form);
    return e;
}

Endpoint Endpoint::statusExtras::clearWatched(const QString& id)
{
    return del(QStringLiteral("api/v1/statuses/%1/watched").arg(id));
}

Endpoint Endpoint::statusExtras::continueWatching()
{
    return get(QStringLiteral("api/v1/videos/continue"));
}

Endpoint Endpoint::statusExtras::dislike(const QString& id)
{
    return post(QStringLiteral("api/v1/statuses/%1/dislike").arg(id));
}

// ---- Accounts -------------------------------------------------------------

Endpoint Endpoint::accounts::verifyCredentials()
{
    return get(QStringLiteral("api/v1/accounts/verify_credentials"));
}

Endpoint Endpoint::accounts::fetch(const QString& id)
{
    return get(QStringLiteral("api/v1/accounts/%1").arg(id));
}

Endpoint Endpoint::accounts::statuses(const QString& id, bool onlyMedia,
                                      bool excludeReplies)
{
    Endpoint e = get(QStringLiteral("api/v1/accounts/%1/statuses").arg(id));
    e.withQueryIf(onlyMedia, QStringLiteral("only_media"), QStringLiteral("true"));
    e.withQueryIf(excludeReplies, QStringLiteral("exclude_replies"),
                  QStringLiteral("true"));
    return e;
}

Endpoint Endpoint::accounts::statuses(const QString& id, const ProfilePostFilter& filter)
{
    Endpoint e = get(QStringLiteral("api/v1/accounts/%1/statuses").arg(id));
    const QString yes = QStringLiteral("true");
    e.withQueryIf(filter.pinned, QStringLiteral("pinned"), yes);
    e.withQueryIf(filter.excludeReplies && !filter.pinned,
                  QStringLiteral("exclude_replies"), yes);
    e.withQueryIf(filter.excludeReblogs, QStringLiteral("exclude_reblogs"), yes);
    e.withQueryIf(filter.onlyMedia || !filter.mediaType.isEmpty(),
                  QStringLiteral("only_media"), yes);
    e.withQueryIf(!filter.mediaType.isEmpty(), QStringLiteral("media_type"),
                  filter.mediaType);
    e.withQueryIf(!filter.tagged.isEmpty(), QStringLiteral("tagged"), filter.tagged);
    return e;
}

Endpoint Endpoint::accounts::tagged(const QString& id)
{
    return get(QStringLiteral("api/v1.1/accounts/%1/tagged").arg(id));
}

Endpoint Endpoint::accounts::familiarFollowers(const QStringList& ids)
{
    Endpoint e = get(QStringLiteral("api/v1/accounts/familiar_followers"),
                     QStringLiteral("read:follows"));
    for (const QString& id : ids) {
        e.withQuery(QStringLiteral("id[]"), id);
    }
    return e;
}

Endpoint Endpoint::accounts::endorsements()
{
    return get(QStringLiteral("api/v1/endorsements"), QStringLiteral("read:accounts"));
}

Endpoint Endpoint::accounts::follow(const QString& id, bool showReblogs, bool notify)
{
    Endpoint e = post(QStringLiteral("api/v1/accounts/%1/follow").arg(id), kFollow);
    QUrlQuery form;
    // 05 §6 — Nextcloud Social honours `reblogs` here and enforces it in the
    // timeline query rather than by filtering a page.
    form.addQueryItem(QStringLiteral("reblogs"), boolText(showReblogs));
    form.addQueryItem(QStringLiteral("notify"),  boolText(notify));
    e.withFormBody(form);
    return e;
}

Endpoint Endpoint::accounts::unfollow(const QString& id)
{
    return post(QStringLiteral("api/v1/accounts/%1/unfollow").arg(id), kFollow);
}

Endpoint Endpoint::accounts::block(const QString& id, bool on)
{
    return post(QStringLiteral("api/v1/accounts/%1/%2")
                    .arg(id, on ? QStringLiteral("block") : QStringLiteral("unblock")),
                kFollow);
}

Endpoint Endpoint::accounts::mute(const QString& id, bool notifications,
                                  int durationSeconds)
{
    Endpoint e = post(QStringLiteral("api/v1/accounts/%1/mute").arg(id), kFollow);
    QUrlQuery form;
    form.addQueryItem(QStringLiteral("notifications"), boolText(notifications));
    if (durationSeconds > 0) {
        form.addQueryItem(QStringLiteral("duration"), QString::number(durationSeconds));
    }
    e.withFormBody(form);
    return e;
}

Endpoint Endpoint::accounts::unmute(const QString& id)
{
    return post(QStringLiteral("api/v1/accounts/%1/unmute").arg(id), kFollow);
}

Endpoint Endpoint::accounts::relationships(const QStringList& ids)
{
    Endpoint e = get(QStringLiteral("api/v1/accounts/relationships"));
    for (const QString& id : ids) {
        e.withQuery(QStringLiteral("id[]"), id);
    }
    return e;
}

Endpoint Endpoint::accounts::searchFollowing(const QString& query, int limit)
{
    Endpoint e = search(query, limit);
    e.withQuery(QStringLiteral("following"), QStringLiteral("true"));
    return e;
}

Endpoint Endpoint::accounts::lists(const QString& id)
{
    return get(QStringLiteral("api/v1/accounts/%1/lists").arg(id), QStringLiteral("read:lists"));
}

Endpoint Endpoint::accounts::search(const QString& query, int limit)
{
    // 07 §2 — this route specifically, for the composer's @ autocomplete.
    // No client substitutes /api/v2/search for it, and Nextcloud Social
    // serves it precisely because a composer needs it.
    Endpoint e = get(QStringLiteral("api/v1/accounts/search"));
    e.withQuery(QStringLiteral("q"), query);
    e.withQuery(QStringLiteral("resolve"), QStringLiteral("false"));
    e.withQuery(QStringLiteral("limit"), QString::number(std::clamp(limit, 1, 40)));
    return e;
}

bool ProfileUpdate::isEmpty() const
{
    return !displayName && !note && !avatar && !header && !fields && !locked
        && !discoverable && !indexable && !bot && !privacy && !sensitive;
}

ProfileUpdate ProfileUpdate::withoutIdentity() const
{
    ProfileUpdate rest = *this;
    rest.displayName.reset();
    rest.avatar.reset();
    rest.header.reset();
    return rest;
}

namespace {

/// One part of a multipart/form-data body. A field's name and value are
/// written as they are: neither may carry the boundary, which is random.
void appendPart(QByteArray& body, const QByteArray& boundary, const QString& name,
                const QByteArray& value, const QString& filename = {},
                const QString& mimeType = {})
{
    body += "--" + boundary + "\r\n";
    body += "Content-Disposition: form-data; name=\"" + name.toUtf8() + '"';
    if (!filename.isEmpty()) {
        QString safe = filename;
        safe.remove(u'"');
        safe.remove(u'\r');
        safe.remove(u'\n');
        body += "; filename=\"" + safe.toUtf8() + '"';
    }
    body += "\r\n";
    if (!mimeType.isEmpty()) {
        body += "Content-Type: " + mimeType.toUtf8() + "\r\n";
    }
    body += "\r\n";
    body += value;
    body += "\r\n";
}

}  // namespace

Endpoint Endpoint::accounts::updateCredentials(const ProfileUpdate& update)
{
    Endpoint e;
    e.method = Method::Patch;
    e.path   = QStringLiteral("api/v1/accounts/update_credentials");
    e.scope  = kWrite;

    // A boundary no field can contain by chance: 32 random hex digits.
    const QByteArray boundary =
        "AlohaBoundary" + QUuid::createUuid().toByteArray(QUuid::Id128);
    QByteArray body;
    const auto field = [&](const QString& name, const QString& value) {
        appendPart(body, boundary, name, value.toUtf8());
    };
    if (update.displayName) {
        field(QStringLiteral("display_name"), *update.displayName);
    }
    if (update.note) {
        field(QStringLiteral("note"), *update.note);
    }
    if (update.avatar) {
        appendPart(body, boundary, QStringLiteral("avatar"), update.avatar->data,
                   update.avatar->filename, update.avatar->mimeType);
    }
    if (update.header) {
        appendPart(body, boundary, QStringLiteral("header"), update.header->data,
                   update.header->filename, update.header->mimeType);
    }
    if (update.fields) {
        const qsizetype rows = std::max<qsizetype>(update.fields->size(),
                                                   update.previousFieldCount);
        for (qsizetype i = 0; i < rows; ++i) {
            const bool kept = i < update.fields->size();
            field(QStringLiteral("fields_attributes[%1][name]").arg(i),
                  kept ? update.fields->at(i).name : QString());
            field(QStringLiteral("fields_attributes[%1][value]").arg(i),
                  kept ? update.fields->at(i).value : QString());
        }
    }
    if (update.locked) {
        field(QStringLiteral("locked"), boolText(*update.locked));
    }
    if (update.discoverable) {
        field(QStringLiteral("discoverable"), boolText(*update.discoverable));
    }
    if (update.indexable) {
        field(QStringLiteral("indexable"), boolText(*update.indexable));
    }
    if (update.bot) {
        field(QStringLiteral("bot"), boolText(*update.bot));
    }
    if (update.privacy) {
        field(QStringLiteral("source[privacy]"), *update.privacy);
    }
    if (update.sensitive) {
        field(QStringLiteral("source[sensitive]"), boolText(*update.sensitive));
    }
    body += "--" + boundary + "--\r\n";
    e.body = body;
    e.contentType = "multipart/form-data; boundary=" + boundary;
    return e;
}

Endpoint Endpoint::accounts::removeAvatar()
{
    return del(QStringLiteral("api/v1/profile/avatar"));
}

Endpoint Endpoint::accounts::removeHeader()
{
    return del(QStringLiteral("api/v1/profile/header"));
}

Endpoint Endpoint::accounts::note(const QString& id, const QString& text)
{
    Endpoint e = post(QStringLiteral("api/v1/accounts/%1/note").arg(id));
    QUrlQuery form;
    form.addQueryItem(QStringLiteral("comment"), text);
    e.withFormBody(form);
    return e;
}

// ---- Notifications --------------------------------------------------------

namespace {
void applyTypeFilters(Endpoint& e, const QStringList& types,
                      const QStringList& excludeTypes)
{
    for (const QString& t : types) {
        e.withQuery(QStringLiteral("types[]"), t);
    }
    for (const QString& t : excludeTypes) {
        e.withQuery(QStringLiteral("exclude_types[]"), t);
    }
}
}  // namespace

Endpoint Endpoint::notifications::listV2(const QStringList& types,
                                         const QStringList& excludeTypes)
{
    Endpoint e = get(QStringLiteral("api/v2/notifications"),
                     QStringLiteral("read:notifications"));
    applyTypeFilters(e, types, excludeTypes);
    return e;
}

Endpoint Endpoint::notifications::listV1(const QStringList& types,
                                         const QStringList& excludeTypes)
{
    Endpoint e = get(QStringLiteral("api/v1/notifications"),
                     QStringLiteral("read:notifications"));
    applyTypeFilters(e, types, excludeTypes);
    return e;
}

Endpoint Endpoint::notifications::unreadCountV2()
{
    return get(QStringLiteral("api/v2/notifications/unread_count"),
               QStringLiteral("read:notifications"));
}

Endpoint Endpoint::notifications::unreadCountV1()
{
    return get(QStringLiteral("api/v1/notifications/unread_count"),
               QStringLiteral("read:notifications"));
}

Endpoint Endpoint::notifications::groupAccounts(const QString& groupKey)
{
    return get(QStringLiteral("api/v2/notifications/%1/accounts").arg(groupKey),
               QStringLiteral("read:notifications"));
}

Endpoint Endpoint::notifications::policy()
{
    return get(QStringLiteral("api/v2/notifications/policy"),
               QStringLiteral("read:notifications"));
}

Endpoint Endpoint::notifications::setPolicy(const QJsonObject& payload)
{
    Endpoint e;
    e.method = Method::Patch;
    e.path   = QStringLiteral("api/v2/notifications/policy");
    e.scope  = QStringLiteral("write:notifications");
    e.withJsonBody(payload);
    return e;
}

Endpoint Endpoint::notifications::requests()
{
    return get(QStringLiteral("api/v1/notifications/requests"),
               QStringLiteral("read:notifications"));
}

Endpoint Endpoint::notifications::acceptRequest(const QString& id)
{
    return post(QStringLiteral("api/v1/notifications/requests/%1/accept").arg(id),
                QStringLiteral("write:notifications"));
}

Endpoint Endpoint::notifications::dismissRequest(const QString& id)
{
    return post(QStringLiteral("api/v1/notifications/requests/%1/dismiss").arg(id),
                QStringLiteral("write:notifications"));
}

// ---- Instance --------------------------------------------------------------

Endpoint Endpoint::instance::v2()   { return get(QStringLiteral("api/v2/instance")); }
Endpoint Endpoint::instance::v1()   { return get(QStringLiteral("api/v1/instance")); }
Endpoint Endpoint::instance::rules(){ return get(QStringLiteral("api/v1/instance/rules")); }

Endpoint Endpoint::instance::translationLanguages()
{
    return get(QStringLiteral("api/v1/instance/translation_languages"));
}

Endpoint Endpoint::instance::customEmojis()
{
    return get(QStringLiteral("api/v1/custom_emojis"));
}

Endpoint Endpoint::instance::preferences()
{
    return get(QStringLiteral("api/v1/preferences"));
}

// ---- OAuth -----------------------------------------------------------------

Endpoint Endpoint::oauth::registerApp(const QString& clientName,
                                      const QStringList& redirectUris,
                                      const QString& scopes, const QString& website)
{
    Endpoint e = post(QStringLiteral("api/v1/apps"), {});
    QUrlQuery form;
    form.addQueryItem(QStringLiteral("client_name"), clientName);
    // 03 §4 — Nextcloud Social splits redirect_uris on newlines, and Mastodon
    // accepts a list. A 422 is the signal to retry with one URI.
    form.addQueryItem(QStringLiteral("redirect_uris"),
                      redirectUris.join(QChar(u'\n')));
    form.addQueryItem(QStringLiteral("scopes"), scopes);
    form.addQueryItem(QStringLiteral("website"), website);
    e.withFormBody(form);
    return e;
}

Endpoint Endpoint::oauth::token(const QJsonObject& form)
{
    Endpoint e = post(QStringLiteral("oauth/token"), {});
    QUrlQuery q;
    for (auto it = form.constBegin(); it != form.constEnd(); ++it) {
        q.addQueryItem(it.key(), it.value().toString());
    }
    e.withFormBody(q);
    return e;
}

Endpoint Endpoint::oauth::revoke(const QString& clientId, const QString& clientSecret,
                                 const QString& token)
{
    Endpoint e = post(QStringLiteral("oauth/revoke"), {});
    QUrlQuery form;
    form.addQueryItem(QStringLiteral("client_id"), clientId);
    form.addQueryItem(QStringLiteral("client_secret"), clientSecret);
    form.addQueryItem(QStringLiteral("token"), token);
    e.withFormBody(form);
    return e;
}

Endpoint Endpoint::oauth::verifyApp()
{
    return get(QStringLiteral("api/v1/apps/verify_credentials"));
}

// ---- Misc ------------------------------------------------------------------

Endpoint Endpoint::misc::search(const QString& query, const QString& type,
                                bool resolve, int limit)
{
    Endpoint e = get(QStringLiteral("api/v2/search"));
    e.withQuery(QStringLiteral("q"), query);
    e.withQueryIf(!type.isEmpty(), QStringLiteral("type"), type);
    e.withQueryIf(resolve, QStringLiteral("resolve"), QStringLiteral("true"));
    e.withQuery(QStringLiteral("limit"), QString::number(std::clamp(limit, 1, 40)));
    return e;
}

Endpoint Endpoint::misc::search(const QString& query, const QString& type, bool resolve,
                                int limit, int offset)
{
    Endpoint e = search(query, type, resolve, limit);
    e.withQueryIf(offset > 0, QStringLiteral("offset"), QString::number(offset));
    return e;
}

// ---- Announcements. G17. ---------------------------------------------------

Endpoint Endpoint::announcements::list()
{
    return get(QStringLiteral("api/v1/announcements"));
}

Endpoint Endpoint::announcements::dismiss(const QString& id)
{
    return post(QStringLiteral("api/v1/announcements/%1/dismiss").arg(id));
}

Endpoint Endpoint::announcements::addReaction(const QString& id, const QString& emoji)
{
    return put(QStringLiteral("api/v1/announcements/%1/reactions/%2")
                   .arg(id, QString::fromLatin1(QUrl::toPercentEncoding(emoji))));
}

Endpoint Endpoint::announcements::removeReaction(const QString& id, const QString& emoji)
{
    return del(QStringLiteral("api/v1/announcements/%1/reactions/%2")
                   .arg(id, QString::fromLatin1(QUrl::toPercentEncoding(emoji))));
}

Endpoint Endpoint::misc::markers(const QStringList& timelines)
{
    Endpoint e = get(QStringLiteral("api/v1/markers"));
    for (const QString& t : timelines) {
        e.withQuery(QStringLiteral("timeline[]"), t);
    }
    return e;
}

Endpoint Endpoint::misc::setMarkers(const QString& homeLastRead,
                                    const QString& notificationsLastRead)
{
    Endpoint e = post(QStringLiteral("api/v1/markers"));
    QUrlQuery form;
    if (!homeLastRead.isEmpty()) {
        form.addQueryItem(QStringLiteral("home[last_read_id]"), homeLastRead);
    }
    if (!notificationsLastRead.isEmpty()) {
        form.addQueryItem(QStringLiteral("notifications[last_read_id]"),
                          notificationsLastRead);
    }
    e.withFormBody(form);
    return e;
}

Endpoint Endpoint::misc::filtersV2()
{
    return get(QStringLiteral("api/v2/filters"), QStringLiteral("read:filters"));
}

Endpoint Endpoint::misc::mediaStatus(const QString& id)
{
    return get(QStringLiteral("api/v1/media/%1").arg(id));
}

Endpoint Endpoint::misc::uploadedMedia(const QString& id, const QString& description,
                                       const QString& focus)
{
    Endpoint e;
    e.method = Method::Put;
    e.path   = QStringLiteral("api/v1/media/%1").arg(id);
    e.scope  = kWrite;
    QUrlQuery form;
    form.addQueryItem(QStringLiteral("description"), description);
    // G50 — "x,y", each -1..1, y up: where the picture's subject is.
    if (!focus.isEmpty()) {
        form.addQueryItem(QStringLiteral("focus"), focus);
    }
    e.withFormBody(form);
    return e;
}

Endpoint Endpoint::misc::mediaFromNextcloudFile(const QString& path,
                                                const QString& description)
{
    // 07 §6 — the bytes are copied server-side, so a picture already on the
    // Nextcloud never travels to the machine and back.
    Endpoint e = post(QStringLiteral("api/v1/media/from-file"));
    // The person's Files: the server takes their Nextcloud login only.
    e.auth = Auth::NextcloudLogin;
    QUrlQuery form;
    form.addQueryItem(QStringLiteral("path"), path);
    form.addQueryItem(QStringLiteral("description"), description);
    e.withFormBody(form);
    return e;
}


// ---- Saved timelines and conversations. 05 §10, §12. ----------------------

Endpoint Endpoint::timelines::bookmarks()
{
    return get(QStringLiteral("api/v1/bookmarks"), QStringLiteral("read:bookmarks"));
}

Endpoint Endpoint::timelines::favourites()
{
    return get(QStringLiteral("api/v1/favourites"), QStringLiteral("read:favourites"));
}

Endpoint Endpoint::timelines::conversations()
{
    return get(QStringLiteral("api/v1/conversations"));
}

Endpoint Endpoint::timelines::markConversationRead(const QString& id)
{
    return post(QStringLiteral("api/v1/conversations/%1/read").arg(id));
}

Endpoint Endpoint::timelines::markAllConversationsRead()
{
    return post(QStringLiteral("api/v1/conversations/read_all"));
}

Endpoint Endpoint::timelines::removeConversation(const QString& id)
{
    return del(QStringLiteral("api/v1/conversations/%1").arg(id));
}

// ---- Status neighbours ----------------------------------------------------

Endpoint Endpoint::statuses::favouritedBy(const QString& id)
{
    return get(QStringLiteral("api/v1/statuses/%1/favourited_by").arg(id));
}

Endpoint Endpoint::statuses::rebloggedBy(const QString& id)
{
    return get(QStringLiteral("api/v1/statuses/%1/reblogged_by").arg(id));
}

Endpoint Endpoint::statuses::card(const QString& id)
{
    return get(QStringLiteral("api/v1/statuses/%1/card").arg(id));
}

Endpoint Endpoint::statuses::delivery(const QString& id)
{
    return get(QStringLiteral("api/v1/statuses/%1/delivery").arg(id));
}

// ---- Polls ----------------------------------------------------------------

Endpoint Endpoint::polls::fetch(const QString& id)
{
    return get(QStringLiteral("api/v1/polls/%1").arg(id));
}

Endpoint Endpoint::polls::vote(const QString& id, const QList<int>& choices)
{
    Endpoint e = post(QStringLiteral("api/v1/polls/%1/votes").arg(id));
    QUrlQuery form;
    // Mastodon takes choices[] as repeated form items, and so does Nextcloud
    // Social's PollService. A single-choice poll still sends a list.
    for (const int choice : choices) {
        form.addQueryItem(QStringLiteral("choices[]"), QString::number(choice));
    }
    e.withFormBody(form);
    return e;
}

// ---- Reactions, quotes, interaction policy --------------------------------

Endpoint Endpoint::reactions::list(const QString& statusId)
{
    return get(QStringLiteral("api/v1/statuses/%1/reactions").arg(statusId));
}

Endpoint Endpoint::reactions::react(const QString& statusId, const QString& name)
{
    Endpoint e = post(QStringLiteral("api/v1/statuses/%1/react").arg(statusId));
    QUrlQuery form;
    form.addQueryItem(QStringLiteral("name"), name);
    e.withFormBody(form);
    return e;
}

Endpoint Endpoint::reactions::unreact(const QString& statusId, const QString& name)
{
    Endpoint e = post(QStringLiteral("api/v1/statuses/%1/unreact").arg(statusId));
    QUrlQuery form;
    form.addQueryItem(QStringLiteral("name"), name);
    e.withFormBody(form);
    return e;
}

Endpoint Endpoint::quotes::of(const QString& statusId)
{
    return get(QStringLiteral("api/v1/statuses/%1/quotes").arg(statusId));
}

Endpoint Endpoint::quotes::revoke(const QString& statusId, const QString& quotingId)
{
    return post(QStringLiteral("api/v1/statuses/%1/quotes/%2/revoke")
                    .arg(statusId, quotingId));
}

Endpoint Endpoint::quotes::interactionPolicy(const QString& statusId)
{
    return get(QStringLiteral("api/v1/statuses/%1/interaction_policy").arg(statusId));
}

Endpoint Endpoint::quotes::setInteractionPolicy(const QString& statusId,
                                                const QJsonObject& policy)
{
    Endpoint e = put(QStringLiteral("api/v1/statuses/%1/interaction_policy")
                         .arg(statusId));
    e.withJsonBody(policy);
    return e;
}

// ---- Account neighbours ---------------------------------------------------

Endpoint Endpoint::accounts::followers(const QString& id)
{
    return get(QStringLiteral("api/v1/accounts/%1/followers").arg(id));
}

Endpoint Endpoint::accounts::following(const QString& id)
{
    return get(QStringLiteral("api/v1/accounts/%1/following").arg(id));
}

Endpoint Endpoint::accounts::featuredTags(const QString& id)
{
    return get(QStringLiteral("api/v1/accounts/%1/featured_tags").arg(id));
}

Endpoint Endpoint::accounts::listsContaining(const QString& id)
{
    return get(QStringLiteral("api/v1/accounts/%1/lists").arg(id),
               QStringLiteral("read:lists"));
}

Endpoint Endpoint::accounts::endorse(const QString& id, bool on)
{
    return post(QStringLiteral("api/v1/accounts/%1/%2")
                    .arg(id, on ? QStringLiteral("pin") : QStringLiteral("unpin")),
                kFollow);
}

Endpoint Endpoint::accounts::removeFromFollowers(const QString& id)
{
    return post(QStringLiteral("api/v1/accounts/%1/remove_from_followers").arg(id),
                kFollow);
}

// ---- Safety. 11 §2. -------------------------------------------------------

Endpoint Endpoint::moderation::report(const QString& accountId,
                                      const QStringList& statusIds,
                                      const QString& comment, bool forward,
                                      const QString& category,
                                      const QStringList& ruleIds)
{
    Endpoint e = post(QStringLiteral("api/v1/reports"), QStringLiteral("write:reports"));
    QJsonObject payload{
        {QStringLiteral("account_id"), accountId},
        {QStringLiteral("comment"), comment},
        {QStringLiteral("forward"), forward},
    };
    if (!category.isEmpty()) {
        payload.insert(QStringLiteral("category"), category);
    }
    if (!statusIds.isEmpty()) {
        QJsonArray ids;
        for (const QString& id : statusIds) {
            ids.append(id);
        }
        payload.insert(QStringLiteral("status_ids"), ids);
    }
    // Only meaningful with category "violation"; sending it otherwise is a
    // 422 on Mastodon and ignored on Nextcloud Social.
    if (!ruleIds.isEmpty() && category == QStringLiteral("violation")) {
        QJsonArray rules;
        for (const QString& id : ruleIds) {
            rules.append(id);
        }
        payload.insert(QStringLiteral("rule_ids"), rules);
    }
    e.withJsonBody(payload);
    return e;
}

Endpoint Endpoint::moderation::blocks()
{
    return get(QStringLiteral("api/v1/blocks"), QStringLiteral("read:blocks"));
}

Endpoint Endpoint::moderation::mutes()
{
    return get(QStringLiteral("api/v1/mutes"), QStringLiteral("read:mutes"));
}

Endpoint Endpoint::moderation::domainBlocks()
{
    return get(QStringLiteral("api/v1/domain_blocks"), QStringLiteral("read:blocks"));
}

Endpoint Endpoint::moderation::blockDomain(const QString& domain)
{
    Endpoint e = post(QStringLiteral("api/v1/domain_blocks"),
                      QStringLiteral("write:blocks"));
    QUrlQuery form;
    form.addQueryItem(QStringLiteral("domain"), domain);
    e.withFormBody(form);
    return e;
}

Endpoint Endpoint::moderation::unblockDomain(const QString& domain)
{
    Endpoint e = del(QStringLiteral("api/v1/domain_blocks"),
                     QStringLiteral("write:blocks"));
    e.withQuery(QStringLiteral("domain"), domain);
    return e;
}

// ---- Lists. 05 §10. -------------------------------------------------------

namespace {

void applyListFields(Endpoint& e, const QString& title, const QString& repliesPolicy,
                     bool exclusive)
{
    QUrlQuery form;
    form.addQueryItem(QStringLiteral("title"), title);
    if (!repliesPolicy.isEmpty()) {
        form.addQueryItem(QStringLiteral("replies_policy"), repliesPolicy);
    }
    form.addQueryItem(QStringLiteral("exclusive"), boolText(exclusive));
    e.withFormBody(form);
}

}  // namespace

Endpoint Endpoint::lists::all()
{
    return get(QStringLiteral("api/v1/lists"), QStringLiteral("read:lists"));
}

Endpoint Endpoint::lists::create(const QString& title, const QString& repliesPolicy,
                                 bool exclusive)
{
    Endpoint e = post(QStringLiteral("api/v1/lists"), QStringLiteral("write:lists"));
    applyListFields(e, title, repliesPolicy, exclusive);
    return e;
}

Endpoint Endpoint::lists::update(const QString& id, const QString& title,
                                 const QString& repliesPolicy, bool exclusive)
{
    Endpoint e = put(QStringLiteral("api/v1/lists/%1").arg(id),
                     QStringLiteral("write:lists"));
    applyListFields(e, title, repliesPolicy, exclusive);
    return e;
}

Endpoint Endpoint::lists::remove(const QString& id)
{
    return del(QStringLiteral("api/v1/lists/%1").arg(id), QStringLiteral("write:lists"));
}

Endpoint Endpoint::lists::accounts(const QString& id)
{
    return get(QStringLiteral("api/v1/lists/%1/accounts").arg(id),
               QStringLiteral("read:lists"));
}

Endpoint Endpoint::lists::addAccounts(const QString& id, const QStringList& accountIds)
{
    Endpoint e = post(QStringLiteral("api/v1/lists/%1/accounts").arg(id),
                      QStringLiteral("write:lists"));
    QUrlQuery form;
    for (const QString& accountId : accountIds) {
        form.addQueryItem(QStringLiteral("account_ids[]"), accountId);
    }
    e.withFormBody(form);
    return e;
}

Endpoint Endpoint::lists::removeAccounts(const QString& id,
                                         const QStringList& accountIds)
{
    Endpoint e = del(QStringLiteral("api/v1/lists/%1/accounts").arg(id),
                     QStringLiteral("write:lists"));
    for (const QString& accountId : accountIds) {
        e.withQuery(QStringLiteral("account_ids[]"), accountId);
    }
    return e;
}

// ---- Discovery. 05 §8. ----------------------------------------------------

Endpoint Endpoint::discovery::trendingTags()
{
    return get(QStringLiteral("api/v1/trends/tags"));
}

Endpoint Endpoint::discovery::trendingStatuses()
{
    return get(QStringLiteral("api/v1/trends/statuses"));
}

Endpoint Endpoint::discovery::directory(const QString& order, bool local, int offset)
{
    Endpoint e = get(QStringLiteral("api/v1/directory"));
    e.withQuery(QStringLiteral("order"), order);
    e.withQueryIf(local, QStringLiteral("local"), QStringLiteral("true"));
    e.withQuery(QStringLiteral("limit"), QStringLiteral("40"));
    e.withQueryIf(offset > 0, QStringLiteral("offset"), QString::number(offset));
    return e;
}

Endpoint Endpoint::discovery::trendingLinks()
{
    return get(QStringLiteral("api/v1/trends/links"));
}

Endpoint Endpoint::discovery::suggestions(int limit)
{
    Endpoint e = get(QStringLiteral("api/v2/suggestions"));
    e.withQuery(QStringLiteral("limit"), QString::number(std::clamp(limit, 1, 80)));
    return e;
}

Endpoint Endpoint::discovery::dismissSuggestion(const QString& accountId)
{
    return del(QStringLiteral("api/v1/suggestions/%1").arg(accountId));
}

Endpoint Endpoint::discovery::followedTags()
{
    return get(QStringLiteral("api/v1/followed_tags"), kFollow);
}

Endpoint Endpoint::discovery::tag(const QString& name)
{
    return get(QStringLiteral("api/v1/tags/%1").arg(name));
}

Endpoint Endpoint::discovery::followTag(const QString& name, bool on)
{
    return post(QStringLiteral("api/v1/tags/%1/%2")
                    .arg(name, on ? QStringLiteral("follow")
                                  : QStringLiteral("unfollow")),
                kFollow);
}

// ---- Scheduled posts. 07 §7. ----------------------------------------------

Endpoint Endpoint::scheduled::all()
{
    return get(QStringLiteral("api/v1/scheduled_statuses"));
}

Endpoint Endpoint::scheduled::fetch(const QString& id)
{
    return get(QStringLiteral("api/v1/scheduled_statuses/%1").arg(id));
}

Endpoint Endpoint::scheduled::reschedule(const QString& id, const QDateTime& when)
{
    Endpoint e = put(QStringLiteral("api/v1/scheduled_statuses/%1").arg(id));
    QUrlQuery form;
    form.addQueryItem(QStringLiteral("scheduled_at"),
                      when.toUTC().toString(Qt::ISODate));
    e.withFormBody(form);
    return e;
}

Endpoint Endpoint::scheduled::cancel(const QString& id)
{
    return del(QStringLiteral("api/v1/scheduled_statuses/%1").arg(id));
}

// ---- Stories. 06 §6. ------------------------------------------------------

Endpoint Endpoint::stories::carousel()
{
    return get(QStringLiteral("api/v1/stories/carousel"));
}

Endpoint Endpoint::stories::mine()
{
    return get(QStringLiteral("api/v1/stories/self"));
}

Endpoint Endpoint::stories::forAccount(const QString& accountId)
{
    return get(QStringLiteral("api/v1/accounts/%1/stories").arg(accountId));
}

Endpoint Endpoint::stories::create(const QString& mediaId, const QString& caption,
                                   int durationSeconds)
{
    Endpoint e = post(QStringLiteral("api/v1/stories"));
    QUrlQuery form;
    form.addQueryItem(QStringLiteral("media_id"), mediaId);
    if (!caption.isEmpty()) {
        form.addQueryItem(QStringLiteral("caption"), caption);
    }
    // 06 §6 — the bounds are the client's as well as the server's, because a
    // story that outlives its promise is the one bug this feature cannot have.
    form.addQueryItem(QStringLiteral("duration"),
                      QString::number(std::clamp(durationSeconds, 3, 30)));
    e.withFormBody(form);
    return e;
}

Endpoint Endpoint::stories::remove(const QString& id)
{
    return del(QStringLiteral("api/v1/stories/%1").arg(id));
}

Endpoint Endpoint::stories::markSeen(const QString& id)
{
    return post(QStringLiteral("api/v1/stories/%1/seen").arg(id));
}

Endpoint Endpoint::stories::react(const QString& id, const QString& emoji)
{
    Endpoint e = post(QStringLiteral("api/v1.2/stories/react"));
    QUrlQuery form;
    form.addQueryItem(QStringLiteral("sid"), id);
    form.addQueryItem(QStringLiteral("reaction"), emoji.left(kMaxReaction));
    e.withFormBody(form);
    return e;
}

Endpoint Endpoint::stories::reply(const QString& id, const QString& text)
{
    Endpoint e = post(QStringLiteral("api/v1.2/stories/comment"));
    QUrlQuery form;
    form.addQueryItem(QStringLiteral("sid"), id);
    form.addQueryItem(QStringLiteral("caption"), text.left(kMaxReply));
    e.withFormBody(form);
    return e;
}

Endpoint Endpoint::stories::viewers(const QString& id)
{
    return get(QStringLiteral("api/v1.2/stories/viewers")).withQuery(QStringLiteral("sid"), id);
}

Endpoint Endpoint::stories::answers(const QString& id)
{
    return get(QStringLiteral("api/v1.2/stories/reactions")).withQuery(QStringLiteral("sid"), id);
}

// ---- Filters, follow requests, preferences --------------------------------

Endpoint Endpoint::misc::createFilter(const QJsonObject& payload)
{
    Endpoint e = post(QStringLiteral("api/v2/filters"), QStringLiteral("write:filters"));
    e.withJsonBody(payload);
    return e;
}

Endpoint Endpoint::misc::updateFilter(const QString& id, const QJsonObject& payload)
{
    Endpoint e = put(QStringLiteral("api/v2/filters/%1").arg(id),
                     QStringLiteral("write:filters"));
    e.withJsonBody(payload);
    return e;
}

Endpoint Endpoint::misc::addFilterStatus(const QString& filterId, const QString& statusId)
{
    Endpoint e = post(QStringLiteral("api/v2/filters/%1/statuses").arg(filterId),
                      QStringLiteral("write:filters"));
    e.withJsonBody(QJsonObject{{QStringLiteral("status_id"), statusId}});
    return e;
}

Endpoint Endpoint::misc::removeFilter(const QString& id)
{
    return del(QStringLiteral("api/v2/filters/%1").arg(id),
               QStringLiteral("write:filters"));
}

Endpoint Endpoint::misc::followRequests()
{
    return get(QStringLiteral("api/v1/follow_requests"), kFollow);
}

Endpoint Endpoint::misc::authorizeFollowRequest(const QString& accountId)
{
    return post(QStringLiteral("api/v1/follow_requests/%1/authorize").arg(accountId),
                kFollow);
}

Endpoint Endpoint::misc::rejectFollowRequest(const QString& accountId)
{
    return post(QStringLiteral("api/v1/follow_requests/%1/reject").arg(accountId),
                kFollow);
}

Endpoint Endpoint::misc::setPreferences(const QJsonObject& payload)
{
    // 02 §6 — Nextcloud Social accepts a write here; Mastodon does not, and
    // the capability probe is what decides whether this is ever sent.
    Endpoint e = post(QStringLiteral("api/v1/preferences"));
    e.withJsonBody(payload);
    return e;
}

// ---- Wellbeing. 02 §8. -----------------------------------------------------

Endpoint Endpoint::wellbeing::breakReminder()
{
    return get(QStringLiteral("api/v1/social/break_reminder"));
}

Endpoint Endpoint::wellbeing::setBreakReminder(int minutes)
{
    Endpoint e;
    e.method = Method::Patch;
    e.path   = QStringLiteral("api/v1/social/break_reminder");
    e.scope  = kWrite;
    e.withJsonBody(QJsonObject{{QStringLiteral("minutes"), minutes}});
    return e;
}

}  // namespace aloha::network

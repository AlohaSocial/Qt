// SPDX-License-Identifier: GPL-3.0-or-later
// The routes only Nextcloud Social has, answered as its controllers answer
// them (nextcloud/social, lib/Controller — the line of each is in
// SocialEndpoints.h), including who they refuse: a plain Nextcloud route
// given the Social token, a route that wants the password confirmed given an
// app password. A client that asks the wrong way must fail here as it would
// there.
#include "aloha/network/testing/MockServer.h"

#include <QDate>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimeZone>
#include <QUrlQuery>

namespace aloha::network::testing {
namespace {

QByteArray json(const QJsonObject& o) { return QJsonDocument(o).toJson(QJsonDocument::Compact); }
QByteArray json(const QJsonArray& a) { return QJsonDocument(a).toJson(QJsonDocument::Compact); }

QByteArray error(const char* text)
{
    return json(QJsonObject{{QStringLiteral("error"), QString::fromUtf8(text)}});
}

QJsonObject person(const QString& id, const QString& name, const QString& acct)
{
    return {{QStringLiteral("id"), id},
            {QStringLiteral("username"), name},
            {QStringLiteral("acct"), acct},
            {QStringLiteral("display_name"), name},
            {QStringLiteral("avatar"), QString()}};
}

QJsonObject aPost(int n, const QString& text)
{
    return {{QStringLiteral("id"), QString::number(n)},
            {QStringLiteral("uri"), QStringLiteral("https://cloud.example/s/%1").arg(n)},
            {QStringLiteral("url"), QStringLiteral("https://cloud.example/@alice/%1").arg(n)},
            {QStringLiteral("created_at"), QStringLiteral("2025-12-22T10:00:00.000Z")},
            {QStringLiteral("content"), QStringLiteral("<p>%1</p>").arg(text)},
            {QStringLiteral("visibility"), QStringLiteral("public")},
            {QStringLiteral("account"), person(QStringLiteral("1"), QStringLiteral("alice"), QStringLiteral("alice"))}};
}

/// Twelve months up to this one, oldest first, as StatisticsService's.
QJsonObject months(int seed)
{
    QJsonObject out;
    const QDate first(QDate::currentDate().year(), QDate::currentDate().month(), 1);
    for (int back = 11; back >= 0; --back) {
        out[first.addMonths(-back).toString(QStringLiteral("yyyy-MM"))] = (back * seed) % 9;
    }
    return out;
}

QJsonObject statisticsAnswer(int days)
{
    QJsonArray hours;
    for (int h = 0; h < 24; ++h) {
        hours.append(h % 6);
    }
    QJsonArray weekdays;
    for (int d = 0; d < 7; ++d) {
        weekdays.append(QJsonObject{{QStringLiteral("day"), d}, {QStringLiteral("posts"), d + 1},
                                    {QStringLiteral("engagement"), d * 3}, {QStringLiteral("average"), d * 0.5}});
    }
    const auto named = [](const QString& name, int count) {
        return QJsonObject{{QStringLiteral("name"), name}, {QStringLiteral("count"), count}};
    };
    const auto host = [](const QString& name, int count) {
        return QJsonObject{{QStringLiteral("host"), name}, {QStringLiteral("count"), count}};
    };
    const auto partner = [](const QString& account, int replies, bool followed) {
        return QJsonObject{{QStringLiteral("id"), QStringLiteral("https://other.example/users/") + account},
                           {QStringLiteral("account"), account + QStringLiteral("@other.example")},
                           {QStringLiteral("replies"), replies}, {QStringLiteral("followed"), followed}};
    };
    return {
        {QStringLiteral("account"), QJsonObject{{QStringLiteral("acct"), QStringLiteral("alice")},
             {QStringLiteral("display_name"), QStringLiteral("Alice")}, {QStringLiteral("created_at"), QStringLiteral("2024-01-02T03:04:05.000Z")},
             {QStringLiteral("followers"), 120}, {QStringLiteral("following"), 80}}},
        {QStringLiteral("posts"), QJsonObject{{QStringLiteral("total"), 42}, {QStringLiteral("originals"), 20}, {QStringLiteral("replies"), 12},
             {QStringLiteral("boosts"), 10}, {QStringLiteral("with_media"), 9}, {QStringLiteral("sensitive"), 1}}},
        {QStringLiteral("engagement"), QJsonObject{{QStringLiteral("likes"), 210}, {QStringLiteral("boosts"), 33}, {QStringLiteral("replies"), 41},
             {QStringLiteral("quotes"), 2}, {QStringLiteral("likes_per_post"), 6.6}, {QStringLiteral("boosts_per_post"), 1.0},
             {QStringLiteral("replies_per_post"), 1.3}, {QStringLiteral("quotes_per_post"), 0.1}}},
        {QStringLiteral("engagement_sources"), QJsonObject{{QStringLiteral("servers"), QJsonArray{host(QStringLiteral("other.example"), 90)}},
             {QStringLiteral("local_share"), 12.5}, {QStringLiteral("counted"), 120}}},
        {QStringLiteral("visibility"), QJsonObject{{QStringLiteral("public"), 25}, {QStringLiteral("unlisted"), 4},
             {QStringLiteral("private"), 3}, {QStringLiteral("direct"), 0}}},
        {QStringLiteral("rates"), QJsonObject{{QStringLiteral("total"), 286}, {QStringLiteral("per_post"), 8.9}, {QStringLiteral("applause"), 6.6},
             {QStringLiteral("amplification"), 1.0}, {QStringLiteral("conversation"), 1.3}, {QStringLiteral("per_follower"), 7.45},
             {QStringLiteral("median"), 4}, {QStringLiteral("best"), 61}, {QStringLiteral("silent"), 3}, {QStringLiteral("silent_share"), 9.4}}},
        {QStringLiteral("by_month"), months(5)},
        {QStringLiteral("engagement_by_month"), months(7)},
        {QStringLiteral("by_hour"), hours},
        {QStringLiteral("by_weekday"), weekdays},
        {QStringLiteral("best_hour"), QJsonObject{{QStringLiteral("hour"), 19}, {QStringLiteral("average"), 12.5}, {QStringLiteral("posts"), 5}}},
        {QStringLiteral("content"), QJsonArray{
             QJsonObject{{QStringLiteral("key"), QStringLiteral("with_media")}, {QStringLiteral("posts"), 9}, {QStringLiteral("engagement"), 120}, {QStringLiteral("average"), 13.3}},
             QJsonObject{{QStringLiteral("key"), QStringLiteral("text_only")}, {QStringLiteral("posts"), 23}, {QStringLiteral("engagement"), 166}, {QStringLiteral("average"), 7.2}}}},
        {QStringLiteral("hashtags"), QJsonArray{named(QStringLiteral("photography"), 7), named(QStringLiteral("nextcloud"), 4)}},
        {QStringLiteral("hashtag_performance"), QJsonArray{}},
        {QStringLiteral("audience"), QJsonObject{{QStringLiteral("by_month"), months(4)}, {QStringLiteral("instances"), QJsonArray{host(QStringLiteral("other.example"), 40)}},
             {QStringLiteral("local_share"), 20.0}, {QStringLiteral("counted"), 120}, {QStringLiteral("capped"), false}, {QStringLiteral("starter_pack_joins"), 0}}},
        {QStringLiteral("best"), QJsonArray{QJsonObject{{QStringLiteral("id"), QStringLiteral("4242")}, {QStringLiteral("url"), QStringLiteral("https://cloud.example/@alice/4242")},
             {QStringLiteral("published_at"), QStringLiteral("2026-11-02T10:00:00.000Z")}, {QStringLiteral("excerpt"), QStringLiteral("The harbour at six in the morning")},
             {QStringLiteral("likes"), 50}, {QStringLiteral("boosts"), 6}, {QStringLiteral("replies"), 5}, {QStringLiteral("quotes"), 0}, {QStringLiteral("score"), 61}}}},
        {QStringLiteral("reach"), QJsonObject{{QStringLiteral("followers"), 120}, {QStringLiteral("known_boosters"), 8}, {QStringLiteral("unknown_boosters"), 2},
             {QStringLiteral("listed"), 100}, {QStringLiteral("instances"), 31}, {QStringLiteral("networks"), QJsonArray{}}}},
        {QStringLiteral("activity"), QJsonObject{{QStringLiteral("originals"), months(3)}, {QStringLiteral("replies"), months(2)}, {QStringLiteral("boosts"), months(1)}}},
        {QStringLiteral("consistency"), QJsonObject{{QStringLiteral("active_days"), 25}, {QStringLiteral("span_days"), 90}, {QStringLiteral("share"), 27.8},
             {QStringLiteral("streak"), 5}, {QStringLiteral("longest_gap"), 11}}},
        {QStringLiteral("media"), QJsonObject{{QStringLiteral("images"), 12}, {QStringLiteral("described"), 9}, {QStringLiteral("described_share"), 75.0}}},
        {QStringLiteral("partners"), QJsonObject{{QStringLiteral("inbound"), QJsonArray{partner(QStringLiteral("bob"), 6, true)}},
             {QStringLiteral("outbound"), QJsonArray{partner(QStringLiteral("carol"), 4, false)}}, {QStringLiteral("not_followed_share"), 0.0}, {QStringLiteral("listed"), 10}}},
        {QStringLiteral("languages"), QJsonArray{named(QStringLiteral("en"), 20), named(QStringLiteral("de"), 12)}},
        {QStringLiteral("domains"), QJsonArray{named(QStringLiteral("example.org"), 3)}},
        {QStringLiteral("window"), QJsonObject{{QStringLiteral("days"), days}, {QStringLiteral("choices"), QJsonArray{0, 30, 90, 365}}, {QStringLiteral("cached"), false},
             {QStringLiteral("counted"), 42}, {QStringLiteral("capped"), false}, {QStringLiteral("max"), 2000}, {QStringLiteral("followers_counted"), 120},
             {QStringLiteral("first_at"), QStringLiteral("2026-01-02T03:04:05.000Z")}, {QStringLiteral("last_at"), QStringLiteral("2026-12-20T03:04:05.000Z")}}},
    };
}

QJsonObject annualReportsAnswer()
{
    QJsonArray series;
    for (int m = 1; m <= 12; ++m) {
        series.append(QJsonObject{{QStringLiteral("month"), m}, {QStringLiteral("statuses"), m * 2},
                                  {QStringLiteral("following"), 0}, {QStringLiteral("followers"), m}});
    }
    const QJsonObject data{
        {QStringLiteral("archetype"), QStringLiteral("replier")},
        {QStringLiteral("time_series"), series},
        {QStringLiteral("top_hashtags"), QJsonArray{QJsonObject{{QStringLiteral("name"), QStringLiteral("photography")}, {QStringLiteral("count"), 21}},
                                                    QJsonObject{{QStringLiteral("name"), QStringLiteral("travel")}, {QStringLiteral("count"), 9}}}},
        {QStringLiteral("top_statuses"), QJsonObject{{QStringLiteral("by_reblogs"), QStringLiteral("71")}, {QStringLiteral("by_replies"), QJsonValue()},
                                                     {QStringLiteral("by_favourites"), QStringLiteral("71")}}}};
    QJsonObject best = aPost(71, QStringLiteral("The best one"));
    best[u"favourites_count"] = 88;
    best[u"reblogs_count"] = 12;
    return {{QStringLiteral("annual_reports"),
             QJsonArray{QJsonObject{{QStringLiteral("year"), 2026}, {QStringLiteral("data"), data}, {QStringLiteral("schema_version"), 1},
                                    {QStringLiteral("share_url"), QJsonValue()}, {QStringLiteral("account_id"), QStringLiteral("1")}}}},
            {QStringLiteral("accounts"), QJsonArray{person(QStringLiteral("1"), QStringLiteral("alice"), QStringLiteral("alice"))}},
            {QStringLiteral("statuses"), QJsonArray{best}}};
}

QJsonObject blueskyIdentityAnswer()
{
    return {{QStringLiteral("handle"), QStringLiteral("alice.cloud.example")},
            {QStringLiteral("did"), QStringLiteral("did:plc:abc")},
            {QStringLiteral("url"), QStringLiteral("https://bsky.app/profile/alice.cloud.example")},
            {QStringLiteral("state"), QStringLiteral("active")},
            {QStringLiteral("active"), true},
            {QStringLiteral("recovery_key"), false},
            {QStringLiteral("assigned_handle"), QStringLiteral("alice.cloud.example")},
            {QStringLiteral("custom_handle"), QJsonValue()},
            {QStringLiteral("custom_handle_broken"), false},
            {QStringLiteral("publish_blocks"), false}};
}

/// InterestService::state().
QJsonObject interestsAnswer(const QJsonObject& kept)
{
    const bool learning = kept.value(u"learning").toBool();
    const bool paused = kept.value(u"paused").toBool();
    QJsonArray tags;
    if (kept.value(u"tags").toBool()) {
        int rank = 0;
        for (const char* tag : {"photography", "nextcloud", "lisbon", "cooking"}) {
            tags.append(QJsonObject{{QStringLiteral("tag"), QString::fromLatin1(tag)}, {QStringLiteral("rank"), ++rank},
                                    {QStringLiteral("source"), QStringLiteral("learned")}, {QStringLiteral("pinned"), false},
                                    {QStringLiteral("score"), 9.5 / rank}, {QStringLiteral("trend"), QStringLiteral("flat")}});
        }
    }
    const QJsonObject settings{
        {QStringLiteral("enabled"), true}, {QStringLiteral("learning"), learning}, {QStringLiteral("paused"), paused},
        {QStringLiteral("instancePaused"), false}, {QStringLiteral("languages"), kept.value(u"languages")},
        {QStringLiteral("noticeAcknowledged"), kept.value(u"noticeAcknowledged")},
        {QStringLiteral("active"), learning && !paused && kept.value(u"noticeAcknowledged").toBool()}};
    return {{QStringLiteral("settings"), settings}, {QStringLiteral("interests"), tags},
            {QStringLiteral("candidates"), QJsonArray{}}, {QStringLiteral("thin"), tags.isEmpty()}, {QStringLiteral("cap"), 25}};
}

/// Plain Nextcloud routes: `#[NoAdminRequired]` and no `#[PublicPage]`.
bool takesOnlyTheNextcloudLogin(const QString& path, const QByteArray& method)
{
    return path.startsWith(QLatin1String("/api/v1/social/bluesky/"))
        || path == QLatin1String("/api/v1/timelines/bluesky")
        || path.startsWith(QLatin1String("/api/v1/review"))
        || path == QLatin1String("/api/v1/migration/move") || path == QLatin1String("/api/v1/migration/aliases")
        || path == QLatin1String("/api/v1/migration/announcement") || path == QLatin1String("/api/v1/account/delete")
        || path.startsWith(QLatin1String("/api/v1/migration/people"))
        || (path.endsWith(QLatin1String("/calendar/import")) && method == "POST");
}

/// `#[PasswordConfirmationRequired]`.
bool wantsThePasswordConfirmed(const QString& path, const QByteArray& method)
{
    return (path == QLatin1String("/api/v1/social/bluesky/handle") && method == "POST")
        || (path == QLatin1String("/api/v1/migration/move") && method != "GET");
}

}  // namespace

QJsonObject& MockServer::socialState()
{
    if (social_.isEmpty()) {
        social_ = QJsonObject{
            {QStringLiteral("ai_content"), QJsonObject{{QStringLiteral("hide"), false}}},
            {QStringLiteral("counts"), QJsonObject{{QStringLiteral("hide"), false}}},
            {QStringLiteral("files_comments"), QJsonObject{{QStringLiteral("enabled"), true}}},
            {QStringLiteral("direct_messages"), QJsonObject{{QStringLiteral("from"), QStringLiteral("all")}}},
            {QStringLiteral("notification_delivery"),
             QJsonObject{{QStringLiteral("mode"), QStringLiteral("instant")},
                         {QStringLiteral("times"), QJsonArray{QStringLiteral("08:00"), QStringLiteral("18:00")}},
                         {QStringLiteral("passthrough"), QJsonObject{{QStringLiteral("direct"), true}, {QStringLiteral("mentions_from_followed"), false}}},
                         {QStringLiteral("quiet"), QJsonObject{{QStringLiteral("from"), QString()}, {QStringLiteral("to"), QString()}}}}},
            {QStringLiteral("held"),
             QJsonArray{QJsonObject{{QStringLiteral("id"), QStringLiteral("31")}, {QStringLiteral("account_id"), QStringLiteral("https://cloud.example/@alice")},
                                    {QStringLiteral("username"), QStringLiteral("alice")}, {QStringLiteral("reason"), QStringLiteral("first_post")},
                                    {QStringLiteral("text"), QStringLiteral("My first <b>post</b>")}, {QStringLiteral("spoiler_text"), QString()},
                                    {QStringLiteral("visibility"), QStringLiteral("public")}, {QStringLiteral("media_count"), 2},
                                    {QStringLiteral("created_at"), QStringLiteral("2026-12-22T10:00:00.000Z")}}}},
            {QStringLiteral("channels"),
             QJsonArray{QJsonObject{{QStringLiteral("id"), QStringLiteral("1")}, {QStringLiteral("actor_id"), QStringLiteral("https://cloud.example/@alice_channel")},
                                    {QStringLiteral("handle"), QStringLiteral("alice_channel")}, {QStringLiteral("name"), QStringLiteral("Alice's videos")},
                                    {QStringLiteral("description"), QString()}, {QStringLiteral("default"), true}}}},
            {QStringLiteral("apps"),
             QJsonArray{QJsonObject{{QStringLiteral("id"), 7}, {QStringLiteral("name"), QStringLiteral("Tusky")}, {QStringLiteral("website"), QStringLiteral("https://tusky.app")},
                                    {QStringLiteral("scopes"), QJsonArray{QStringLiteral("read"), QStringLiteral("write")}},
                                    {QStringLiteral("created_at"), 1790000000}, {QStringLiteral("last_used_at"), 1797000000},
                                    {QStringLiteral("expires_at"), 0}, {QStringLiteral("signed_in"), true}},
                        QJsonObject{{QStringLiteral("id"), 9}, {QStringLiteral("name"), QStringLiteral("Aloha Social")}, {QStringLiteral("website"), QString()},
                                    {QStringLiteral("scopes"), QJsonArray{QStringLiteral("read")}},
                                    {QStringLiteral("created_at"), 1796000000}, {QStringLiteral("last_used_at"), 1797900000},
                                    {QStringLiteral("expires_at"), 0}, {QStringLiteral("signed_in"), true}}}},
            {QStringLiteral("feeds"),
             QJsonArray{QJsonObject{{QStringLiteral("uri"), QStringLiteral("at://a/feed/1")}, {QStringLiteral("name"), QStringLiteral("Science")},
                                    {QStringLiteral("description"), QStringLiteral("Posts about it")}, {QStringLiteral("avatar"), QString()}}}},
            {QStringLiteral("recap"), QJsonObject{{QStringLiteral("enabled"), false}, {QStringLiteral("this_week"), 4}, {QStringLiteral("last_week"), 7}}},
            {QStringLiteral("interests"),
             QJsonObject{{QStringLiteral("learning"), true}, {QStringLiteral("paused"), false}, {QStringLiteral("languages"), QJsonArray{}},
                         {QStringLiteral("noticeAcknowledged"), true}, {QStringLiteral("tags"), true}}},
            {QStringLiteral("less"), QJsonArray{}},
            {QStringLiteral("allowed"), QJsonArray{person(QStringLiteral("61"), QStringLiteral("Erin"), QStringLiteral("erin@other.example")),
                                                   person(QStringLiteral("62"), QStringLiteral("Dana"), QStringLiteral("dana"))}},
            {QStringLiteral("large_account"), false},
            {QStringLiteral("bluesky_off"), false},
        };
    }
    return social_;
}

void MockServer::setSocial(const QString& key, const QJsonValue& value) { socialState()[key] = value; }

QJsonValue MockServer::social(const QString& key) { return socialState().value(key); }

std::optional<MockServer::Route> MockServer::socialRoute(const QString& rawPath, const QUrlQuery& query,
                                                         const LoggedRequest& request)
{
    if (flavour_ != Flavour::NextcloudRewritten && flavour_ != Flavour::NextcloudNoRewrite) {
        return std::nullopt;
    }
    QString path = rawPath;
    if (!pathIsUnderApiBase(path)) {
        return std::nullopt;
    }
    const QByteArray& method = request.method;
    const bool get = method == "GET";
    const bool isPost = method == "POST";
    const QJsonObject body = QJsonDocument::fromJson(request.body).object();

    // Who is asking, as Nextcloud and Social's MastodonApiController decide it.
    const bool basic = request.authorization.startsWith("Basic ");
    const QByteArray login = basic ? QByteArray::fromBase64(request.authorization.sliced(6)) : QByteArray();
    if (basic && (!login.startsWith("alice:") || login == "alice:" || login == "alice:wrong")) {
        return Route{401, QByteArrayLiteral(R"({"message":"Current user is not logged in"})")};
    }
    if (takesOnlyTheNextcloudLogin(path, method) && !basic) {
        if (path.endsWith(QLatin1String("/calendar/import"))) {
            return Route{403, error("this route takes the Nextcloud session: the web app signed in to Nextcloud, "
                                    "or a Nextcloud app password sent with OCS-APIRequest: true")};
        }
        return Route{401, QByteArrayLiteral(R"({"message":"Current user is not logged in"})")};
    }
    if (wantsThePasswordConfirmed(path, method) && login != "alice:nextcloud-password") {
        return Route{403, QByteArrayLiteral(R"({"message":"Password confirmation is required"})")};
    }
    QJsonObject& state = socialState();

    // ---- For you ----------------------------------------------------------------
    if (path == QLatin1String("/api/v1/interests") && get) {
        return Route{200, json(interestsAnswer(state.value(u"interests").toObject()))};
    }
    // Four posts with a reason each, where the test asks for them; else
    // MockServer's long feed.
    if (path == QLatin1String("/api/v1/timelines/interests") && get && state.contains(u"reasons")) {
        QJsonArray page;
        int n = 300;
        for (const char* reason : {"interest", "followed", "popular", "related"}) {
            QJsonObject post = aPost(++n, QStringLiteral("Something %1").arg(QLatin1String(reason)));
            post[u"interest"] = QJsonObject{{QStringLiteral("tags"), QJsonArray{QStringLiteral("photography")}},
                                            {QStringLiteral("reason"), QLatin1String(reason)}};
            post[u"account"] = person(QStringLiteral("2"), QStringLiteral("bob"), QStringLiteral("bob@other.example"));
            if (!state.value(u"less").toArray().contains(QString::number(n))) {
                page.append(post);
            }
        }
        return Route{200, json(page)};
    }
    if (path == QLatin1String("/api/v1/interests/reset") && isPost) {
        QJsonObject kept = state.value(u"interests").toObject();
        kept[u"tags"] = false;
        state[u"interests"] = kept;
        return Route{200, json(interestsAnswer(kept))};
    }
    if (path == QLatin1String("/api/v1/interests/settings") && method == "PUT") {
        QJsonObject kept = state.value(u"interests").toObject();
        for (const char* key : {"learning", "paused", "languages", "noticeAcknowledged"}) {
            if (body.contains(QLatin1String(key))) {
                kept[QLatin1String(key)] = body.value(QLatin1String(key));
            }
        }
        state[u"interests"] = kept;
        return Route{200, json(interestsAnswer(kept))};
    }
    if (path == QLatin1String("/api/v1/interests/signals") && isPost) {
        if (!interestsAnswer(state.value(u"interests").toObject()).value(u"settings").toObject().value(u"active").toBool()) {
            return Route{403, json(QJsonObject{{QStringLiteral("error"), QStringLiteral("Nothing is learned from this account's reading")},
                                               {QStringLiteral("reason"), QStringLiteral("learning_off")}})};
        }
        return Route{204, {}};
    }
    if (path.startsWith(QLatin1String("/api/v1/interests/less/"))) {
        QJsonArray less;
        const QString id = path.section(u'/', -1);
        const QJsonArray before = state.value(u"less").toArray();
        for (const QJsonValue& v : before) {
            if (v.toString() != id) {
                less.append(v);
            }
        }
        if (isPost) {
            less.append(id);
        }
        state[u"less"] = less;
        return Route{200, QByteArrayLiteral("[]")};
    }

    // ---- Bluesky -------------------------------------------------------------
    if (path.startsWith(QLatin1String("/api/v1/social/bluesky/")) && state.value(u"bluesky_off").toBool()) {
        return Route{404, error("Bluesky is not enabled on this server")};
    }
    if (path == QLatin1String("/api/v1/social/bluesky/identity") && get) {
        return Route{200, json(blueskyIdentityAnswer())};
    }
    if (path == QLatin1String("/api/v1/social/bluesky/state") && isPost) {
        QJsonObject identity = blueskyIdentityAnswer();
        identity[u"active"] = body.value(u"active");
        return Route{200, json(identity)};
    }
    if (path == QLatin1String("/api/v1/social/bluesky/publish-blocks") && isPost) {
        return Route{200, json(QJsonObject{{QStringLiteral("publish_blocks"), body.value(u"publish")}})};
    }
    if (path == QLatin1String("/api/v1/social/bluesky/handle")) {
        QJsonObject identity = blueskyIdentityAnswer();
        identity.remove(QStringLiteral("publish_blocks"));   // only identity and state carry it
        if (isPost) {
            identity[u"handle"] = body.value(u"handle");
            identity[u"custom_handle"] = body.value(u"handle");
        }
        return Route{200, json(identity)};
    }
    if (path == QLatin1String("/api/v1/social/bluesky/follow-from") && isPost) {
        return Route{202, json(QJsonObject{{QStringLiteral("import"), QJsonObject{{QStringLiteral("id"), QStringLiteral("5")}, {QStringLiteral("kind"), QStringLiteral("bluesky_follows")},
                                                                                  {QStringLiteral("status"), QStringLiteral("queued")}}},
                                           {QStringLiteral("account"), body.value(u"account")}})};
    }
    if (path == QLatin1String("/api/v1/social/bluesky/feeds")) {
        QJsonArray feeds = state.value(u"feeds").toArray();
        if (isPost) {
            const QJsonObject feed{{QStringLiteral("uri"), body.value(u"feed")}, {QStringLiteral("name"), QStringLiteral("Cats")},
                                   {QStringLiteral("description"), QString()}, {QStringLiteral("avatar"), QString()}};
            feeds.append(feed);
            state[u"feeds"] = feeds;
            return Route{200, json(QJsonObject{{QStringLiteral("feed"), feed}})};
        }
        if (method == "DELETE") {
            QJsonArray kept;
            for (const QJsonValue& f : std::as_const(feeds)) {
                if (f.toObject().value(u"uri").toString() != query.queryItemValue(QStringLiteral("uri"), QUrl::FullyDecoded)) {
                    kept.append(f);
                }
            }
            state[u"feeds"] = kept;
            return Route{200, QByteArrayLiteral("[]")};
        }
        return Route{200, json(QJsonObject{{QStringLiteral("feeds"), feeds}})};
    }
    if (path == QLatin1String("/api/v1/social/bluesky/feeds/suggested")) {
        return Route{200, json(QJsonObject{{QStringLiteral("feeds"), QJsonArray{QJsonObject{
            {QStringLiteral("uri"), QStringLiteral("at://b/feed/2")}, {QStringLiteral("name"), QStringLiteral("Cats")},
            {QStringLiteral("description"), QStringLiteral("Posts about it")}, {QStringLiteral("avatar"), QString()}}}}})};
    }
    if (path == QLatin1String("/api/v1/social/bluesky/trends")) {
        return Route{200, json(QJsonObject{{QStringLiteral("trends"), QJsonArray{
            QJsonObject{{QStringLiteral("topic"), QStringLiteral("eclipse")}, {QStringLiteral("label"), QStringLiteral("Eclipse")},
                        {QStringLiteral("feed"), QStringLiteral("at://t/feed/e")}, {QStringLiteral("search"), QStringLiteral("eclipse")}}}}})};
    }
    if (path == QLatin1String("/api/v1/social/bluesky/suggestions")) {
        return Route{200, json(QJsonObject{{QStringLiteral("accounts"),
                                            QJsonArray{person(QStringLiteral("77"), QStringLiteral("Jay"), QStringLiteral("jay.bsky.social"))}}})};
    }
    if (path == QLatin1String("/api/v1/timelines/bluesky") && get) {
        // Two pages, told apart by max_id: this route sends no Link header.
        const int below = query.queryItemValue(QStringLiteral("max_id")).toInt();
        const int top = below == 0 ? 904 : below - 1;
        QJsonArray page;
        for (int n = top; n > top - 2 && n > 900; --n) {
            page.append(aPost(n, QStringLiteral("From Bluesky %1").arg(n)));
        }
        return Route{200, json(page)};
    }

    // ---- Discover -----------------------------------------------------------------
    if (path == QLatin1String("/api/v2/discover/posts") && get) {
        const int offset = query.queryItemValue(QStringLiteral("offset")).toInt();
        const bool video = query.queryItemValue(QStringLiteral("media")) == QLatin1String("video");
        QJsonArray page;
        for (int n = offset; n < std::min(offset + 4, 6); ++n) {
            QJsonObject post = aPost(520 + n, QStringLiteral("Popular %1").arg(n));
            post[u"sensitive"] = n == 1;
            post[u"media_attachments"] = QJsonArray{QJsonObject{
                {QStringLiteral("id"), QString::number(n)}, {QStringLiteral("type"), video ? QStringLiteral("video") : QStringLiteral("image")},
                {QStringLiteral("url"), QString()}, {QStringLiteral("preview_url"), QString()},
                {QStringLiteral("description"), QStringLiteral("A harbour")}, {QStringLiteral("blurhash"), QStringLiteral("LEHV6nWB2yk8pyo0adR*.7kCMdnj")}}};
            page.append(post);
        }
        return Route{200, json(page)};
    }
    if (path.startsWith(QLatin1String("/api/v1/starter_packs"))) {
        const auto pack = [](const char* id, const char* name, int size, const char* source, const QJsonValue& curator) {
            return QJsonObject{{QStringLiteral("id"), QString::fromLatin1(id)}, {QStringLiteral("name"), QString::fromLatin1(name)},
                               {QStringLiteral("description"), QStringLiteral("People worth following")}, {QStringLiteral("source"), source == nullptr ? QJsonValue() : QJsonValue(QString::fromLatin1(source))},
                               {QStringLiteral("curator"), curator}, {QStringLiteral("url"), QStringLiteral("https://other.example/packs/1")},
                               {QStringLiteral("topic"), QStringLiteral("photography")}, {QStringLiteral("language"), QStringLiteral("en")},
                               {QStringLiteral("size"), size}, {QStringLiteral("accounts"), QJsonArray{}}, {QStringLiteral("unresolved"), QJsonArray{}}};
        };
        if (path == QLatin1String("/api/v1/starter_packs") && get) {
            return Route{200, json(QJsonArray{pack("photographers", "Photographers", 3, "bluesky", QStringLiteral("carol.bsky.social")),
                                              pack("nextcloud", "Nextcloud people", 12, nullptr, QJsonValue())})};
        }
        if (path == QLatin1String("/api/v1/starter_packs/photographers") && get) {
            QJsonObject one = pack("photographers", "Photographers", 3, "bluesky", QStringLiteral("carol.bsky.social"));
            one[u"accounts"] = QJsonArray{person(QStringLiteral("21"), QStringLiteral("Frida"), QStringLiteral("frida@other.example")),
                                          person(QStringLiteral("22"), QStringLiteral("Gus"), QStringLiteral("gus@other.example"))};
            one[u"unresolved"] = QJsonArray{QStringLiteral("late@slow.example")};
            return Route{200, json(one)};
        }
        if (path == QLatin1String("/api/v1/starter_packs/photographers/follow") && isPost) {
            return Route{200, json(QJsonObject{{QStringLiteral("followed"), QJsonArray{QStringLiteral("frida@other.example"), QStringLiteral("gus@other.example")}}})};
        }
        return Route{404, error("Record not found")};
    }

    // ---- The top of one's profile -------------------------------------------------
    if (path == QLatin1String("/api/v1/featured_tags/suggestions") && get) {
        QJsonArray tags;
        for (const QString& name : {QStringLiteral("cycling"), QStringLiteral("bread")}) {
            if (!featuredTags_.contains(name)) {
                tags.append(QJsonObject{{QStringLiteral("name"), name}, {QStringLiteral("history"), QJsonArray{}}});
            }
        }
        return Route{200, json(tags)};
    }
    if (path.startsWith(QLatin1String("/api/v1/featured_tags"))) {
        const auto entity = [](const QString& name) {
            return QJsonObject{{QStringLiteral("id"), QString::number(qHash(name) % 100000)}, {QStringLiteral("name"), name},
                               {QStringLiteral("url"), QStringLiteral("https://cloud.example/tags/") + name},
                               {QStringLiteral("statuses_count"), 3}, {QStringLiteral("last_status_at"), QJsonValue()}};
        };
        if (get) {
            QJsonArray tags;
            for (const QString& name : std::as_const(featuredTags_)) {
                tags.append(entity(name));
            }
            return Route{200, json(tags)};
        }
        if (isPost) {
            const QString name = body.value(u"name").toString().toLower();
            if (name.isEmpty()) {
                return Route{422, error("Name can't be blank")};
            }
            if (!featuredTags_.contains(name)) {
                if (featuredTags_.size() >= 10) {
                    return Route{422, error("Limit of 10 featured tags reached")};
                }
                featuredTags_.append(name);
            }
            return Route{200, json(entity(name))};
        }
        const QString id = path.section(u'/', -1);
        const auto gone = featuredTags_.removeIf([&](const QString& name) { return entity(name).value(u"id").toString() == id; });
        return gone > 0 ? Route{200, QByteArrayLiteral("[]")} : Route{404, error("Record not found")};
    }

    // ---- Collections --------------------------------------------------------------
    if (path.startsWith(QLatin1String("/api/v1/accounts/")) && path.endsWith(QLatin1String("/collections")) && get) {
        if (path.section(u'/', 4, 4) != QLatin1String("7")) {
            return Route{200, QByteArrayLiteral("[]")};
        }
        const auto collection = [&](const char* id, const char* title, int size) {
            return QJsonObject{{QStringLiteral("id"), QString::fromLatin1(id)}, {QStringLiteral("title"), QString::fromLatin1(title)},
                               {QStringLiteral("description"), QStringLiteral("Boats and light")}, {QStringLiteral("visibility"), QStringLiteral("public")},
                               {QStringLiteral("size"), size}, {QStringLiteral("account"), person(QStringLiteral("7"), QStringLiteral("Gia"), QStringLiteral("gia@other.example"))},
                               {QStringLiteral("posts"), QJsonArray{aPost(900, QStringLiteral("One of them"))}}};
        };
        return Route{200, json(QJsonArray{collection("31", "Harbours", 53), collection("32", "Bridges", 1)})};
    }
    if (path == QLatin1String("/api/v1/collections/31/items") && get) {
        const int offset = query.queryItemValue(QStringLiteral("offset")).toInt();
        const int limit = std::clamp(query.queryItemValue(QStringLiteral("limit")).toInt(), 1, 40);
        QJsonArray page;
        for (int n = offset; n < std::min(offset + limit, 53); ++n) {
            // The owner's order, which is not that of the ids.
            page.append(aPost(900 + (n * 7) % 53, QStringLiteral("Harbour %1").arg(n)));
        }
        return Route{200, json(page)};
    }

    if (path == QLatin1String("/api/v1/account/delete") && isPost) {
        QString typed = body.value(u"confirm").toString().trimmed().toLower();
        if (typed.startsWith(u'@')) {
            typed.remove(0, 1);
        }
        if (typed != QLatin1String("alice") && typed != QLatin1String("alice@cloud.example")) {
            return Route{422, json(QJsonObject{{QStringLiteral("status"), -1},
                                               {QStringLiteral("error"), QStringLiteral("type alice@cloud.example to confirm that this is the account to delete")}})};
        }
        return Route{200, json(QJsonObject{{QStringLiteral("result"), QJsonObject{{QStringLiteral("deleted"), true}}}, {QStringLiteral("status"), 1}})};
    }

    // ---- Moving -------------------------------------------------------------------
    const auto refusal = [](const QString& sentence, const char* code) {
        return Route{422, json(QJsonObject{{QStringLiteral("error"), sentence}, {QStringLiteral("code"), QLatin1String(code)}})};
    };
    if (path.startsWith(QLatin1String("/api/v1/migration/move-in"))) {
        const QString handle = body.value(u"handle").toString();
        if (get) {
            const QJsonObject none{{QStringLiteral("status"), QStringLiteral("none")}, {QStringLiteral("acct"), QString()}, {QStringLiteral("at"), 0},
                                   {QStringLiteral("code"), QString()}, {QStringLiteral("error"), QString()}};
            const QJsonObject now = state.value(u"finish").toObject(none);
            QJsonObject next = now;
            if (next.value(u"status") == QLatin1String("pending")) {
                next[u"status"] = QStringLiteral("done");   // confirmed in the browser meanwhile
                state[u"finish"] = next;
            }
            return Route{200, json(now)};
        }
        if (!handle.contains(u'@')) {
            return refusal(QStringLiteral("this is not an account address"), "account-address-invalid");
        }
        if (path.endsWith(QLatin1String("/inspect"))) {
            const auto readable = [](int total, bool yes) { return QJsonObject{{QStringLiteral("total"), total}, {QStringLiteral("readable"), yes}}; };
            return Route{200, json(QJsonObject{{QStringLiteral("account"), QJsonObject{
                {QStringLiteral("id"), QStringLiteral("https://old.example/@alice")}, {QStringLiteral("acct"), QStringLiteral("alice@old.example")},
                {QStringLiteral("name"), QStringLiteral("Alice of old")}, {QStringLiteral("url"), QStringLiteral("https://old.example/@alice")},
                {QStringLiteral("avatar"), QString()}, {QStringLiteral("following"), readable(12, false)}, {QStringLiteral("posts"), readable(340, true)},
                {QStringLiteral("finishable"), true}}}})};
        }
        if (path.endsWith(QLatin1String("/finish"))) {
            state[u"finish"] = QJsonObject{{QStringLiteral("status"), QStringLiteral("pending")}, {QStringLiteral("acct"), handle}, {QStringLiteral("at"), 0},
                                           {QStringLiteral("code"), QString()}, {QStringLiteral("error"), QString()}};
            return Route{200, json(QJsonObject{{QStringLiteral("authorize_url"), QStringLiteral("https://old.example/oauth/authorize?state=1")}})};
        }
        return Route{202, json(QJsonObject{{QStringLiteral("import"), QJsonObject{{QStringLiteral("id"), 60}, {QStringLiteral("kind"), QStringLiteral("move_in")}}}})};
    }
    if (path == QLatin1String("/api/v1/migration/move")) {
        QJsonObject status = state.value(u"move").toObject({{QStringLiteral("moved_to"), QString()}, {QStringLiteral("moved_at"), QJsonValue()}, {QStringLiteral("can_move_at"), 0}});
        if (isPost) {
            const QString confirm = body.value(u"confirm").toString();
            if ((confirm.startsWith(u'@') ? confirm.sliced(1) : confirm).toLower() != QLatin1String("alice@cloud.example")) {
                return refusal(QStringLiteral("type your own handle, alice@cloud.example, to confirm the move"), "confirm-handle");
            }
            if (body.value(u"target").toString().contains(QLatin1String("noalias"))) {
                return refusal(QStringLiteral("the new account does not list this one"), "alias-missing");
            }
            status = {{QStringLiteral("moved_to"), QStringLiteral("https://new.example/@alice")}, {QStringLiteral("moved_at"), 1766000000},
                      {QStringLiteral("can_move_at"), 1766000000 + 30 * 86400}};
        } else if (method == "DELETE") {
            status[u"moved_to"] = QString();
        }
        state[u"move"] = status;
        if (isPost) {
            status[u"target"] = QJsonObject{{QStringLiteral("acct"), QStringLiteral("alice@new.example")}, {QStringLiteral("url"), QStringLiteral("https://new.example/@alice")}};
        }
        return Route{200, json(status)};
    }
    if (path == QLatin1String("/api/v1/migration/aliases")) {
        QJsonArray aliases = state.value(u"aliases").toArray();
        const QString alias = isPost ? body.value(u"alias").toString() : query.queryItemValue(QStringLiteral("alias"), QUrl::FullyDecoded);
        if (isPost) {
            if (!alias.contains(u'@')) {
                return refusal(QStringLiteral("this is not an account address"), "account-address-invalid");
            }
            aliases.append(QStringLiteral("https://%1/@%2").arg(alias.section(u'@', -1), alias.section(u'@', -2, -2)));   // kept as the actor's id
        } else if (method == "DELETE") {
            const auto gone = std::ranges::find(aliases, QJsonValue(alias));
            if (gone != aliases.end()) {
                aliases.erase(gone);
            }
        }
        state[u"aliases"] = aliases;
        return Route{200, json(QJsonObject{{QStringLiteral("aliases"), aliases}})};
    }
    if (path == QLatin1String("/api/v1/migration/announcement") && get) {
        return Route{200, json(QJsonObject{{QStringLiteral("handle"), QStringLiteral("@alice@cloud.example")}, {QStringLiteral("url"), QStringLiteral("https://cloud.example/@alice")},
                                           {QStringLiteral("text"), QStringLiteral("I've moved to the fediverse.")}})};
    }
    if (path == QLatin1String("/api/v1/migration/people") && isPost) {
        QJsonArray handles;
        for (int n = 0; n < 30; ++n) {
            handles.append(QStringLiteral("person%1@threads.net").arg(n));
        }
        return Route{200, json(QJsonObject{{QStringLiteral("handles"), handles}})};
    }
    if (path == QLatin1String("/api/v1/migration/people/find") && isPost) {
        const QJsonArray batch = body.value(u"handles").toArray();
        QJsonArray found;
        if (!batch.isEmpty()) {
            found.append(QJsonObject{{QStringLiteral("handle"), batch.first()}, {QStringLiteral("name"), QStringLiteral("Somebody")},
                                     {QStringLiteral("url"), QStringLiteral("https://threads.net/x")}, {QStringLiteral("avatar"), QString()}});
        }
        return Route{200, json(QJsonObject{{QStringLiteral("checked"), std::min<qsizetype>(batch.size(), 25)}, {QStringLiteral("found"), found}})};
    }

    // ---- Bringing things here -----------------------------------------------------
    if (path == QLatin1String("/api/v1/migration/video") && isPost) {
        const QString url = body.value(u"url").toString();
        const auto refuse = [](const char* sentence, const char* code) {
            return Route{422, json(QJsonObject{{QStringLiteral("error"), QLatin1String(sentence)}, {QStringLiteral("code"), QLatin1String(code)}})};
        };
        if (!url.startsWith(QLatin1String("http"))) {
            return refuse("that is not a video address", "video-address-invalid");
        }
        return Route{200, json(QJsonObject{{QStringLiteral("imported"), url.endsWith(QLatin1String("again")) ? 0 : 1}, {QStringLiteral("skipped"), 0},
                                           {QStringLiteral("already"), url.endsWith(QLatin1String("again")) ? 1 : 0}, {QStringLiteral("media"), 1},
                                           {QStringLiteral("failed"), 0}, {QStringLiteral("failures"), QJsonArray{}}, {QStringLiteral("total"), 1}})};
    }
    if (path.startsWith(QLatin1String("/api/v1/migration/imports"))) {
        QJsonArray jobs = state.value(u"imports").toArray();
        if (method == "DELETE") {
            const int id = path.section(u'/', -1).toInt();
            const auto gone = std::ranges::find_if(jobs, [&](const QJsonValue& job) {
                return job[u"id"].toInt() == id && (job[u"status"] == QLatin1String("done") || job[u"status"] == QLatin1String("failed"));
            });
            if (gone == jobs.end()) {
                return Route{404, json(QJsonObject{{QStringLiteral("error"), QStringLiteral("no finished import of yours has that id")},
                                                   {QStringLiteral("code"), QStringLiteral("import-not-found")}})};
            }
            jobs.erase(gone);
            state[u"imports"] = jobs;
        } else {
            // The background job is done by the time it is asked about again.
            QJsonArray later;
            for (QJsonValue each : std::as_const(jobs)) {
                QJsonObject job = each.toObject();
                if (job.value(u"status") == QLatin1String("queued")) {
                    job[u"status"] = QStringLiteral("running");
                    job[u"total"] = 4;
                    job[u"done"] = 1;
                } else if (job.value(u"status") == QLatin1String("running")) {
                    job[u"status"] = QStringLiteral("done");
                    job[u"done"] = 2;
                    job[u"skipped"] = 1;
                    job[u"failed"] = 1;
                    job[u"report"] = QJsonObject{{QStringLiteral("failed"), QJsonObject{{QStringLiteral("gone@old.example"), QStringLiteral("not found")}}}};
                }
                later.append(job);
            }
            state[u"imports"] = later;
        }
        return Route{200, json(QJsonObject{{QStringLiteral("imports"), jobs}})};
    }
    static const QStringList imported{QStringLiteral("import"), QStringLiteral("follows"), QStringLiteral("blocks"), QStringLiteral("bookmarks"),
                                      QStringLiteral("domain_blocks"), QStringLiteral("mutes"), QStringLiteral("lists"), QStringLiteral("posts")};
    if (path.startsWith(QLatin1String("/api/v1/migration/")) && imported.contains(path.section(u'/', 4)) && isPost) {
        if (!request.body.contains("name=\"file\"; filename=\"")) {
            return Route{400, json(QJsonObject{{QStringLiteral("error"), QStringLiteral("no file was uploaded")}, {QStringLiteral("code"), QStringLiteral("no-file")}})};
        }
        const QString kind = path.section(u'/', 4) == QLatin1String("import") ? QStringLiteral("archive") : path.section(u'/', 4);
        if (kind == QLatin1String("archive") && !request.body.contains("PK")) {
            return Route{400, json(QJsonObject{{QStringLiteral("error"), QStringLiteral("this is not a zip archive")},
                                               {QStringLiteral("code"), QStringLiteral("archive-unreadable")}})};
        }
        QJsonArray jobs = state.value(u"imports").toArray();
        for (const QJsonValue& job : std::as_const(jobs)) {
            if (job[u"kind"] == kind && (job[u"status"] == QLatin1String("queued") || job[u"status"] == QLatin1String("running"))) {
                return Route{409, json(QJsonObject{{QStringLiteral("error"), QStringLiteral("an import of this kind is already running; wait for it to finish")},
                                                   {QStringLiteral("code"), QStringLiteral("import-running")}})};
            }
        }
        const QJsonObject job{{QStringLiteral("id"), 40 + jobs.size()}, {QStringLiteral("kind"), kind}, {QStringLiteral("status"), QStringLiteral("queued")},
                              {QStringLiteral("total"), 0}, {QStringLiteral("done"), 0}, {QStringLiteral("skipped"), 0}, {QStringLiteral("failed"), 0},
                              {QStringLiteral("report"), QJsonObject{}}, {QStringLiteral("options"), QJsonObject{}},
                              {QStringLiteral("created_at"), QStringLiteral("2026-12-22T10:00:00Z")}, {QStringLiteral("updated_at"), QStringLiteral("2026-12-22T10:00:00Z")}};
        jobs.prepend(job);
        state[u"imports"] = jobs;
        return Route{202, json(QJsonObject{{QStringLiteral("import"), job}})};
    }

    // ---- About one post ---------------------------------------------------------
    if (path.startsWith(QLatin1String("/api/v1/places/")) && path.endsWith(QLatin1String("/statuses")) && get) {
        // Two pages, told apart by max_id: no Link header here either.
        const int below = query.queryItemValue(QStringLiteral("max_id")).toInt();
        const int top = below == 0 ? 703 : below - 1;
        QJsonArray page;
        for (int n = top; n > top - 2 && n > 700; --n) {
            QJsonObject post = aPost(n, QStringLiteral("From the harbour %1").arg(n));
            post[u"place"] = QJsonObject{{QStringLiteral("id"), path.section(u'/', -2, -2)}, {QStringLiteral("name"), QStringLiteral("Lisbon")},
                                         {QStringLiteral("country"), QStringLiteral("Portugal")}, {QStringLiteral("lat"), 38.7}, {QStringLiteral("long"), -9.1}};
            page.append(post);
        }
        return Route{200, json(page)};
    }
    if (path == QLatin1String("/api/v1.1/compose/tag") && isPost) {
        QJsonArray people;
        int id = 40;
        const QJsonArray accounts = body.value(u"accounts").toArray();
        for (const QJsonValue& a : accounts) {
            // One it cannot find is left out, not refused.
            const QString acct = a.toString();
            if (!acct.contains(QLatin1String("nobody"))) {
                people.append(person(QString::number(++id), acct.section(u'@', 0, 0), acct));
            }
        }
        return Route{200, json(QJsonObject{{QStringLiteral("tagged_people"), people}})};
    }
    if (path == QLatin1String("/api/v1.1/compose/tag/untagme") && isPost) {
        return Route{200, json(QJsonObject{{QStringLiteral("untagged"), true}})};
    }

    if (isPost && (path.endsWith(QLatin1String("/hide_reply")) || path.endsWith(QLatin1String("/unhide_reply")))) {
        // Only the author of the conversation's first post may.
        const int id = path.section(u'/', -2, -2).toInt();
        if (id == 9) {
            return Route{422, error("only the author of a thread hides its replies")};
        }
        state[u"put_away"] = path.endsWith(QLatin1String("/hide_reply")) ? id : 0;
        return Route{200, json(aPost(id, QStringLiteral("A reply")))};
    }
    if (get && path.endsWith(QLatin1String("/context")) && state.contains(u"put_away")) {
        // A conversation the reader began: two replies, one of them put away.
        QJsonArray replies;
        for (const int id : {801, 802}) {
            const bool away = state.value(u"put_away").toInt() == id;
            if (away && query.queryItemValue(QStringLiteral("with_hidden")) != QLatin1String("true")) {
                continue;
            }
            QJsonObject reply = aPost(id, QStringLiteral("Reply %1").arg(id));
            reply[u"in_reply_to_id"] = path.section(u'/', -2, -2);
            reply[u"account"] = person(QStringLiteral("2"), QStringLiteral("bob"), QStringLiteral("bob@other.example"));
            reply[u"hidden_by_author"] = away;
            reply[u"can_hide"] = true;
            replies.append(reply);
        }
        return Route{200, json(QJsonObject{{QStringLiteral("ancestors"), QJsonArray{}}, {QStringLiteral("descendants"), replies}})};
    }

    if (method == "PUT" && path.endsWith(QLatin1String("/interaction_policy"))) {
        const QString id = path.section(u'/', -2, -2);
        if (id == QLatin1String("9")) {
            return Route{404, error("Record not found")};
        }
        // Each policy only when sent; an unknown value is the default.
        QJsonObject kept = state.value(u"policies").toObject();
        for (const char* key : {"reply_policy", "quote_approval_policy"}) {
            if (body.contains(QLatin1String(key))) {
                kept[QLatin1String(key)] = body.value(QLatin1String(key));
            }
        }
        state[u"policies"] = kept;
        const QString quotes = kept.value(u"quote_approval_policy").toString(QStringLiteral("public"));
        QJsonObject post = aPost(id.toInt(), QStringLiteral("Mine"));
        post[u"reply_policy"] = kept.value(u"reply_policy").toString(QStringLiteral("everyone"));
        post[u"quote_approval"] = QJsonObject{
            {QStringLiteral("automatic"), quotes == QLatin1String("nobody") ? QJsonArray{} : QJsonArray{quotes}},
            {QStringLiteral("manual"), QJsonArray{}}, {QStringLiteral("current_user"), QStringLiteral("automatic")}};
        return Route{200, json(post)};
    }

    // ---- Held posts -------------------------------------------------------------
    if (path == QLatin1String("/api/v1/review") && get) {
        const QJsonArray held = state.value(u"held").toArray();
        QJsonArray reasons;
        for (qsizetype i = 0; i < held.size(); ++i) {
            reasons.append(QStringLiteral("This is the first post from this account"));
        }
        return Route{200, json(QJsonObject{{QStringLiteral("held"), held}, {QStringLiteral("reasons"), reasons}})};
    }
    if (path.startsWith(QLatin1String("/api/v1/review/")) && method == "DELETE") {
        const QString id = path.section(u'/', -1);
        QJsonArray kept;
        const QJsonArray held = state.value(u"held").toArray();
        for (const QJsonValue& h : held) {
            if (h.toObject().value(u"id").toString() != id) {
                kept.append(h);
            }
        }
        if (kept.size() == held.size()) {
            return Route{404, error("no such held post")};
        }
        state[u"held"] = kept;
        return Route{200, json(QJsonObject{{QStringLiteral("withdrawn"), id}})};
    }

    // ---- Calendar -----------------------------------------------------------------
    if (path.endsWith(QLatin1String("/calendar/import")) && isPost) {
        const QString id = path.section(u'/', -3, -3);
        if (id == QLatin1String("404")) {
            return Route{404, error("Event not found")};
        }
        if (id == QLatin1String("409")) {
            return Route{409, error("No writable calendar is available")};
        }
        return Route{200, id == QLatin1String("2")
                              ? json(QJsonObject{{QStringLiteral("imported"), true}, {QStringLiteral("already_imported"), true}})
                              : json(QJsonObject{{QStringLiteral("imported"), true}, {QStringLiteral("calendar"), QStringLiteral("Personal")}})};
    }

    // ---- The account's own switches ---------------------------------------------------
    if (path == QLatin1String("/api/v1/social/ai_content") || path == QLatin1String("/api/v1/social/counts")
        || path == QLatin1String("/api/v1/social/files_comments")) {
        const QString name = path.section(u'/', -1);
        const QString key = name == QLatin1String("files_comments") ? QStringLiteral("enabled") : QStringLiteral("hide");
        if (method == "PATCH") {
            if (!body.value(key).isBool()) {
                return Route{422, error("a boolean is required")};
            }
            state[name] = QJsonObject{{key, body.value(key)}};
        }
        return Route{200, json(state.value(name).toObject())};
    }
    if (path == QLatin1String("/api/v1/social/direct_messages")) {
        if (method == "PATCH") {
            const QString from = body.value(u"from").toString();
            if (from != QLatin1String("all") && from != QLatin1String("following") && from != QLatin1String("none")) {
                return Route{422, error("from must be all, following or none")};
            }
            state[u"direct_messages"] = QJsonObject{{QStringLiteral("from"), from}};
        }
        return Route{200, json(state.value(u"direct_messages").toObject())};
    }
    if (path == QLatin1String("/api/v1/social/notification_delivery")) {
        QJsonObject delivery = state.value(u"notification_delivery").toObject();
        if (method == "PATCH") {
            if (body.contains(u"times") && (body.value(u"times").toArray().isEmpty() || body.value(u"times").toArray().size() > 4)) {
                return Route{422, error("times must name one to four times of day")};
            }
            for (auto it = body.begin(); it != body.end(); ++it) {
                if (it.key() != QLatin1String("passthrough")) {
                    delivery[it.key()] = it.value();
                }
            }
            // Switch by switch: one not named stays as it was.
            QJsonObject passes = delivery.value(u"passthrough").toObject();
            const QJsonObject changed = body.value(u"passthrough").toObject();
            for (auto it = changed.begin(); it != changed.end(); ++it) {
                passes[it.key()] = it.value();
            }
            delivery[QStringLiteral("passthrough")] = passes;
            state[u"notification_delivery"] = delivery;
        }
        return Route{200, json(delivery)};
    }

    if (path == QLatin1String("/api/v1/social/notifications/allowed") && get) {
        return Route{200, json(state.value(u"allowed").toArray())};
    }
    if (path.startsWith(QLatin1String("/api/v1/social/notifications/allowed/")) && method == "DELETE") {
        QJsonArray kept;
        const QJsonArray before = state.value(u"allowed").toArray();
        for (const QJsonValue& a : before) {
            if (a.toObject().value(u"id").toString() != path.section(u'/', -1)) {
                kept.append(a);
            }
        }
        state[u"allowed"] = kept;
        return Route{200, QByteArrayLiteral("[]")};   // also for one who was not allowed
    }

    // ---- Apps with access ----------------------------------------------------------------
    if (path == QLatin1String("/api/v1/authorized_apps") && get) {
        return Route{200, json(state.value(u"apps").toArray())};
    }
    if (path.startsWith(QLatin1String("/api/v1/authorized_apps/")) && method == "DELETE") {
        const int id = path.section(u'/', -1).toInt();
        if (!basic && id != 9) {
            return Route{403, error("a token may only revoke its own authorization; other apps are signed out from the Nextcloud session")};
        }
        QJsonArray kept;
        const QJsonArray apps = state.value(u"apps").toArray();
        for (const QJsonValue& a : apps) {
            if (a.toObject().value(u"id").toInt() != id) {
                kept.append(a);
            }
        }
        if (kept.size() == apps.size()) {
            return Route{404, error("no such authorization")};
        }
        state[u"apps"] = kept;
        return Route{200, QByteArrayLiteral("[]")};
    }

    // ---- Video channels --------------------------------------------------------------------
    if (path == QLatin1String("/api/v1/channels")) {
        QJsonArray channels = state.value(u"channels").toArray();
        if (isPost) {
            const QString handle = body.value(u"handle").toString();
            if (handle.isEmpty() || body.value(u"name").toString().isEmpty()) {
                return Route{422, error("a channel needs a handle and a name")};
            }
            const QJsonObject made{{QStringLiteral("id"), QString::number(channels.size() + 1)}, {QStringLiteral("actor_id"), QStringLiteral("https://cloud.example/@") + handle},
                                   {QStringLiteral("handle"), handle}, {QStringLiteral("name"), body.value(u"name")},
                                   {QStringLiteral("description"), body.value(u"description")}, {QStringLiteral("default"), false}};
            channels.append(made);
            state[u"channels"] = channels;
            return Route{200, json(QJsonObject{{QStringLiteral("channels"), QJsonArray{made}}})};
        }
        return Route{200, json(QJsonObject{{QStringLiteral("channels"), channels}})};
    }
    if (path.startsWith(QLatin1String("/api/v1/channels/")) && method == "PUT") {
        QJsonArray channels = state.value(u"channels").toArray();
        for (qsizetype i = 0; i < channels.size(); ++i) {
            QJsonObject c = channels.at(i).toObject();
            if (c.value(u"id").toString() == path.section(u'/', -1)) {
                c[u"name"] = body.value(u"name");
                c[u"description"] = body.value(u"description");
                channels[i] = c;
                state[u"channels"] = channels;
                return Route{200, json(QJsonObject{{QStringLiteral("channels"), QJsonArray{c}}})};
            }
        }
        return Route{404, error("Record not found")};
    }

    // ---- Your data out -----------------------------------------------------------------------
    if (path == QLatin1String("/api/v1/migration/archive")) {
        if (state.value(u"large_account").toBool()) {
            return Route{get ? 200 : 202, json(QJsonObject{{QStringLiteral("direct"), false}, {QStringLiteral("running"), true}, {QStringLiteral("error"), QJsonValue()},
                                                           {QStringLiteral("folder"), QStringLiteral("Aloha Social Backup")}, {QStringLiteral("file"), QJsonValue()}})};
        }
        return Route{200, json(QJsonObject{{QStringLiteral("direct"), true}})};
    }
    if (path == QLatin1String("/api/v1/migration/export") && get) {
        return Route{200, archiveBytes(), {}, "application/zip"};
    }
    if (path.startsWith(QLatin1String("/api/v1/migration/export/")) && get) {
        const QString kind = path.section(u'/', -1);
        static const QStringList kinds{QStringLiteral("following"), QStringLiteral("followers"), QStringLiteral("blocks"), QStringLiteral("mutes"),
                                       QStringLiteral("lists"), QStringLiteral("bookmarks"), QStringLiteral("domain_blocks")};
        if (!kinds.contains(kind)) {
            return Route{404, error("there is no such list")};
        }
        return Route{200, "Account address\n" + kind.toUtf8() + "@other.example\n", {}, "text/csv; charset=utf-8"};
    }

    // ---- Looking back ---------------------------------------------------------------------------
    if (path.startsWith(QLatin1String("/api/v1/statuses/")) && path.endsWith(QLatin1String("/delivery")) && get) {
        const auto server = [](const char* host, const char* what, int tries) {
            return QJsonObject{{QStringLiteral("host"), QString::fromLatin1(host)}, {QStringLiteral("state"), QString::fromLatin1(what)},
                               {QStringLiteral("tries"), tries}, {QStringLiteral("last"), 1797900000}};
        };
        return Route{200, json(QJsonObject{{QStringLiteral("id"), path.section(u'/', -2, -2)}, {QStringLiteral("delivered"), 1}, {QStringLiteral("sending"), 0},
                                           {QStringLiteral("waiting"), 0}, {QStringLiteral("failing"), 1}, {QStringLiteral("abandoned"), 0}, {QStringLiteral("total"), 2},
                                           {QStringLiteral("retention"), 604800},
                                           {QStringLiteral("instances"), QJsonArray{server("slow.example", "failing", 3), server("other.example", "delivered", 1)}},
                                           {QStringLiteral("bluesky"), QJsonValue()}})};
    }
    if (path == QLatin1String("/api/v1/statistics") && get) {
        const int days = query.queryItemValue(QStringLiteral("days")).toInt();
        return Route{200, json(statisticsAnswer(QList<int>{30, 90, 365}.contains(days) ? days : 0))};
    }
    if (path == QLatin1String("/api/v1/statistics/export") && get) {
        return Route{200, QByteArrayLiteral("section,name,value\nposts,total,42\n"), {}, "text/csv; charset=utf-8"};
    }
    if (path == QLatin1String("/api/v1/annual_reports") && get) {
        return Route{200, json(annualReportsAnswer())};
    }
    if (path.startsWith(QLatin1String("/api/v1/annual_reports/")) && path.endsWith(QLatin1String("/read")) && isPost) {
        return Route{200, QByteArrayLiteral("{}")};
    }
    if (path == QLatin1String("/api/v1/memories/on_this_day") && get) {
        const QDate today = QDate::currentDate();
        const auto memory = [today](int id, const QString& text, int yearsAgo) {
            QJsonObject post = aPost(id, text);
            // Memories have a date relative to today, unlike the fixed sample posts.
            // Local noon round-trips through UTC without changing its local date.
            const QDateTime created(today.addYears(-yearsAgo), QTime(12, 0), QTimeZone::systemTimeZone());
            post[QStringLiteral("created_at")] = created.toUTC().toString(Qt::ISODateWithMs);
            return post;
        };
        return Route{200, json(QJsonArray{memory(601, QStringLiteral("A year ago"), 1),
                                         memory(602, QStringLiteral("Two years ago"), 2)})};
    }
    if (path == QLatin1String("/api/v1/memories/recap")) {
        QJsonObject recap = state.value(u"recap").toObject();
        if (isPost) {
            recap[u"enabled"] = body.value(u"enabled");
            state[u"recap"] = recap;
            return Route{200, json(QJsonObject{{QStringLiteral("enabled"), body.value(u"enabled")}})};
        }
        return Route{200, json(recap)};
    }
    return std::nullopt;
}

QByteArray MockServer::archiveBytes()
{
    // The start of a ZIP and bytes no text has: enough to see that a client
    // keeps them as they are.
    return QByteArray("PK\x03\x04\x14\x00\x00\x00\x08\x00", 10) + QByteArray("\xff\xfe\x00\x80\xc3\x28", 6);
}

}  // namespace aloha::network::testing

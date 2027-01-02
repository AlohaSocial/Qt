// SPDX-License-Identifier: GPL-3.0-or-later
// 12 §2 — Link header parsing, API base discovery, OAuth/PKCE, capability
// detection, and the eight mock-server configurations.
//
// URLs are ordinary escaped literals, not raw strings: moc mis-lexes "//"
// inside a raw string literal. See 12 §2.

#include <QHostAddress>
#include <QTest>
#include <QTimeZone>
#include <QWebSocket>
#include <QWebSocketServer>
#include <QTemporaryFile>
#include <QJsonObject>
#include <QJsonDocument>
#include <QJsonArray>
#include <QDir>
#include <QEventLoop>
#include <QFutureWatcher>
#include <QSignalSpy>
#include <QTcpSocket>
#include <QTimer>
#include <QUrlQuery>

#include "aloha/network/ApiClient.h"
#include "aloha/network/Endpoint.h"
#include "aloha/network/MediaUploader.h"
#include "aloha/network/RateLimiter.h"
#include "aloha/network/StreamingClient.h"
#include "aloha/network/LinkHeader.h"
#include "aloha/network/LoopbackReceiver.h"
#include "aloha/network/Pkce.h"
#include "aloha/network/ServerProbe.h"
#include "aloha/network/testing/MockServer.h"

using namespace aloha::network;
using namespace aloha::network::testing;

namespace {

template <typename T>
T await(QFuture<T> future, int timeoutMs = 5000)
{
    if (!future.isFinished()) {
        QEventLoop loop;
        QFutureWatcher<T> watcher;
        QObject::connect(&watcher, &QFutureWatcherBase::finished, &loop,
                         &QEventLoop::quit);
        watcher.setFuture(future);
        QTimer::singleShot(timeoutMs, &loop, &QEventLoop::quit);
        loop.exec();
    }
    return future.result();
}

}  // namespace

class TestNetwork : public QObject {
    Q_OBJECT

private slots:
    // ---- Link header: 02 §4 ---------------------------------------------

    void parsesBothRelations()
    {
        const auto link = LinkHeader::parse(
            "<https://e.example/api/v1/timelines/home?limit=20&max_id=41>; rel=\"next\", "
            "<https://e.example/api/v1/timelines/home?limit=20&min_id=60>; rel=\"prev\"");
        QVERIFY(link.next.has_value());
        QVERIFY(link.prev.has_value());
        QCOMPARE(QUrlQuery(*link.next).queryItemValue(QStringLiteral("max_id")),
                 QStringLiteral("41"));
        QCOMPARE(QUrlQuery(*link.prev).queryItemValue(QStringLiteral("min_id")),
                 QStringLiteral("60"));
    }

    void filtersSurviveIntoTheCursor()
    {
        // This is why 02 §4 says follow the URL rather than rebuilding it:
        // only_video paging is free precisely because the server put it back.
        const auto link = LinkHeader::parse(
            "<https://e.example/api/v1/timelines/home?only_video=true&max_id=9>; rel=\"next\"");
        QVERIFY(link.next.has_value());
        QCOMPARE(QUrlQuery(*link.next).queryItemValue(QStringLiteral("only_video")),
                 QStringLiteral("true"));
    }

    void handlesSingleRelAndUnquotedAndSpaced()
    {
        QVERIFY(LinkHeader::parse("<https://e.example/a>; rel=\"next\"").next.has_value());
        QVERIFY(LinkHeader::parse("<https://e.example/a>; rel=next").next.has_value());
        QVERIFY(LinkHeader::parse("  <https://e.example/a> ;  rel = \"next\" ")
                    .next.has_value());
        // A rel with several space-separated tokens.
        QVERIFY(LinkHeader::parse("<https://e.example/a>; rel=\"noopener next\"")
                    .next.has_value());
    }

    void absentAndMalformedAreEmptyNotFatal()
    {
        QVERIFY(LinkHeader::parse("").isEmpty());
        QVERIFY(LinkHeader::parse("garbage").isEmpty());
        QVERIFY(LinkHeader::parse("<unterminated; rel=\"next\"").isEmpty());
        QVERIFY(LinkHeader::parse("<https://e.example/a>").isEmpty());  // no rel
        // A malformed first entry must not lose a well-formed second.
        const auto mixed =
            LinkHeader::parse("garbage, <https://e.example/b>; rel=\"prev\"");
        QVERIFY(mixed.prev.has_value());
    }

    void shortPageIsTheLastPage()
    {
        Paginated<int> page;
        page.items = {1, 2, 3};
        QVERIFY(page.looksLikeLastPage(20));
        QVERIFY(!page.looksLikeLastPage(3));
    }

    // ---- PKCE: 03 §4 ------------------------------------------------------

    void pkceMatchesRfc7636TestVector()
    {
        // RFC 7636 appendix B.
        const QString verifier =
            QStringLiteral("dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk");
        QCOMPARE(Pkce::challengeFor(verifier),
                 QStringLiteral("E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM"));
    }

    void generatedVerifiersAreUrlSafeAndUnique()
    {
        const Pkce a = Pkce::generate();
        const Pkce b = Pkce::generate();
        QVERIFY(a.verifier != b.verifier);
        QCOMPARE(a.method, QStringLiteral("S256"));
        for (const QChar c : a.verifier + a.challenge) {
            QVERIFY2(c.isLetterOrNumber() || c == u'-' || c == u'_',
                     "verifier and challenge must be base64url with no padding");
        }
        QCOMPARE(Pkce::challengeFor(a.verifier), a.challenge);
    }

    void stateComparisonIsConstantTimeAndCorrect()
    {
        const QString s = Pkce::generateState();
        QVERIFY(Pkce::constantTimeEquals(s, s));
        QVERIFY(!Pkce::constantTimeEquals(s, s + u'x'));
        QVERIFY(!Pkce::constantTimeEquals(QStringLiteral("abc"), QStringLiteral("abd")));
        QVERIFY(!Pkce::constantTimeEquals(QString(), QStringLiteral("a")));
    }

    // ---- Endpoints: 02 §6 -------------------------------------------------

    void endpointsResolveAgainstANonRootBase()
    {
        // The whole reason 03 §2 exists: a base that is not the root must
        // concatenate rather than replace.
        const QUrl base(QStringLiteral("https://cloud.example/index.php/apps/social/"));
        QCOMPARE(Endpoint::timelines::home().resolve(base).toString(),
                 QStringLiteral("https://cloud.example/index.php/apps/social/"
                                "api/v1/timelines/home"));
        QCOMPARE(Endpoint::statuses::favourite(QStringLiteral("7"), true)
                     .resolve(base).toString(),
                 QStringLiteral("https://cloud.example/index.php/apps/social/"
                                "api/v1/statuses/7/favourite"));
    }

    void narrowingIsOnlySentWhenAskedFor()
    {
        QVERIFY(!Endpoint::timelines::home().resolve(QUrl(QStringLiteral("https://e/")))
                     .toString().contains(QStringLiteral("only_video")));
        QVERIFY(Endpoint::timelines::home({.onlyVideo = true})
                    .resolve(QUrl(QStringLiteral("https://e/")))
                    .toString().contains(QStringLiteral("only_video=true")));
    }

    void shortFilterPassesToEverySource()
    {
        const QUrl base(QStringLiteral("https://e/index.php/apps/social/"));
        const Endpoint::timelines::Narrowing narrow{.onlyMedia = true, .onlyShort = true};
        for (const Endpoint& endpoint : {Endpoint::timelines::home(narrow),
                                        Endpoint::timelines::pub(true, narrow),
                                        Endpoint::timelines::pub(false, narrow),
                                        Endpoint::timelines::interests(narrow)}) {
            const QUrlQuery query(endpoint.resolve(base));
            QCOMPARE(query.queryItemValue(QStringLiteral("only_short")), QStringLiteral("true"));
            QCOMPARE(query.queryItemValue(QStringLiteral("only_media")), QStringLiteral("true"));
            QVERIFY(!query.hasQueryItem(QStringLiteral("only_video")));
        }
    }

    void pagingClampsToTheServersCap()
    {
        // 02 §4 — default 20, cap 50.
        Endpoint e = Endpoint::timelines::home();
        e.paged(500);
        QCOMPARE(e.query.queryItemValue(QStringLiteral("limit")), QStringLiteral("50"));
        Endpoint f = Endpoint::timelines::home();
        f.paged(0);
        QCOMPARE(f.query.queryItemValue(QStringLiteral("limit")), QStringLiteral("1"));
    }

    void unfollowAndUnfavouriteUseTheirOwnRoutes()
    {
        const QUrl base(QStringLiteral("https://e/"));
        QVERIFY(Endpoint::statuses::favourite(QStringLiteral("1"), false)
                    .resolve(base).toString().endsWith(QStringLiteral("/unfavourite")));
        QVERIFY(Endpoint::statuses::reblog(QStringLiteral("1"), false)
                    .resolve(base).toString().endsWith(QStringLiteral("/unreblog")));
    }

    void announcementRoutesEncodeTheEmoji()
    {
        // G17 — an emoji goes into the path percent-encoded.
        const QUrl base(QStringLiteral("https://e/"));
        QCOMPARE(Endpoint::announcements::list().resolve(base).toString(),
                 QStringLiteral("https://e/api/v1/announcements"));
        const Endpoint dismiss = Endpoint::announcements::dismiss(QStringLiteral("4"));
        QCOMPARE(dismiss.method, Endpoint::Method::Post);
        QVERIFY(dismiss.resolve(base).toString().endsWith(
            QStringLiteral("/api/v1/announcements/4/dismiss")));
        const Endpoint add = Endpoint::announcements::addReaction(
            QStringLiteral("4"), QStringLiteral("\U0001F44D"));
        QCOMPARE(add.method, Endpoint::Method::Put);
        QCOMPARE(add.resolve(base).toString(QUrl::FullyEncoded),
                 QStringLiteral("https://e/api/v1/announcements/4/reactions/%F0%9F%91%8D"));
        QCOMPARE(Endpoint::announcements::removeReaction(QStringLiteral("4"),
                                                         QStringLiteral("blobcat"))
                     .method,
                 Endpoint::Method::Delete);
    }

    void markersAskForBothTimelinesAndWriteAForm()
    {
        // G15
        const QUrl base(QStringLiteral("https://e/"));
        const QUrl read = Endpoint::misc::markers(
            {QStringLiteral("home"), QStringLiteral("notifications")}).resolve(base);
        QCOMPARE(QUrlQuery(read).allQueryItemValues(QStringLiteral("timeline[]")),
                 (QStringList{QStringLiteral("home"), QStringLiteral("notifications")}));
        const Endpoint write = Endpoint::misc::setMarkers(QString(), QStringLiteral("9"));
        QCOMPARE(write.method, Endpoint::Method::Post);
        const QUrlQuery form(QString::fromUtf8(write.body));
        QVERIFY(!form.hasQueryItem(QStringLiteral("home[last_read_id]")));
        QCOMPARE(form.queryItemValue(QStringLiteral("notifications[last_read_id]"),
                                     QUrl::FullyDecoded),
                 QStringLiteral("9"));
    }

    // ---- Loopback redirect: 03 §4 ----------------------------------------

    void redirectUriListCoversTheWholePortRangePlusTheScheme()
    {
        const QStringList uris = LoopbackReceiver::candidateRedirectUris();
        QCOMPARE(uris.size(), LoopbackReceiver::kLastPort
                                  - LoopbackReceiver::kFirstPort + 1 + 1);
        QVERIFY(uris.first().startsWith(QStringLiteral("http://127.0.0.1:41337/")));
        QCOMPARE(uris.last(), LoopbackReceiver::customSchemeRedirectUri());
    }

    void loopbackBindsLoopbackOnlyAndDeliversTheCallback()
    {
        LoopbackReceiver receiver;
        const auto redirect = receiver.listen();
        QVERIFY(redirect.has_value());
        QCOMPARE(redirect->host(), QStringLiteral("127.0.0.1"));

        QSignalSpy spy(&receiver, &LoopbackReceiver::redirectReceived);
        QTcpSocket client;
        client.connectToHost(QHostAddress::LocalHost,
                             static_cast<quint16>(redirect->port()));
        QVERIFY(client.waitForConnected(2000));
        client.write("GET /oauth-callback?code=abc&state=xyz HTTP/1.1\r\n"
                     "Host: 127.0.0.1\r\n\r\n");
        QVERIFY(client.waitForBytesWritten(2000));
        QVERIFY(spy.wait(3000));

        const QUrl callback = spy.first().first().toUrl();
        const QUrlQuery query(callback);
        QCOMPARE(query.queryItemValue(QStringLiteral("code")), QStringLiteral("abc"));
        QCOMPARE(query.queryItemValue(QStringLiteral("state")), QStringLiteral("xyz"));
    }

    // ---- API base discovery: 03 §2 ---------------------------------------

    void normalisesEveryDocumentedInputShape()
    {
        const QString expected = QStringLiteral("cloud.example");
        QCOMPARE(ServerProbe::normaliseInput(QStringLiteral("cloud.example")), expected);
        QCOMPARE(ServerProbe::normaliseInput(QStringLiteral("https://cloud.example/")),
                 expected);
        QCOMPARE(ServerProbe::normaliseInput(QStringLiteral("  CLOUD.example  ")),
                 expected);
        QCOMPARE(ServerProbe::normaliseInput(QStringLiteral("@alice@cloud.example")),
                 expected);
        QCOMPARE(ServerProbe::normaliseInput(QStringLiteral("alice@cloud.example")),
                 expected);
        QCOMPARE(ServerProbe::normaliseInput(QStringLiteral("cloud.example/nextcloud")),
                 QStringLiteral("cloud.example/nextcloud"));
        QVERIFY(ServerProbe::normaliseInput(QStringLiteral("not a host")).isEmpty());
        QVERIFY(ServerProbe::normaliseInput(QString()).isEmpty());
    }

    void candidatesAreOrderedRootFirst()
    {
        const QList<QUrl> c = ServerProbe::candidatesFor(QStringLiteral("cloud.example"));
        QCOMPARE(c.size(), 3);
        QCOMPARE(c.at(0).toString(), QStringLiteral("https://cloud.example/"));
        QCOMPARE(c.at(1).toString(),
                 QStringLiteral("https://cloud.example/index.php/apps/social/"));
        QCOMPARE(c.at(2).toString(), QStringLiteral("https://cloud.example/apps/social/"));

        // A typed path adds the subdirectory pair.
        const QList<QUrl> withPath =
            ServerProbe::candidatesFor(QStringLiteral("cloud.example/nc"));
        QCOMPARE(withPath.size(), 5);
        QCOMPARE(withPath.at(3).toString(), QStringLiteral("https://cloud.example/nc/"));
        QCOMPARE(withPath.at(4).toString(),
                 QStringLiteral("https://cloud.example/nc/index.php/apps/social/"));
    }

    void discoversTheRootWhenTheRewriteIsApplied()
    {
        MockServer server(MockServer::Flavour::NextcloudRewritten);
        ServerProbe probe(&server);
        const auto result = await(probe.discover(QStringLiteral("cloud.example")));
        QVERIFY(result.has_value());
        QCOMPARE(result->apiBase, server.expectedApiBase());
        QCOMPARE(result->instance.limits.maxCharacters, 5000);
    }

    /// 12 §2 / 13 Phase 1 — the most important test in the suite.
    void discoversTheAppPrefixWhenTheRewriteIsMissing()
    {
        MockServer server(MockServer::Flavour::NextcloudNoRewrite);
        ServerProbe probe(&server);
        const auto result = await(probe.discover(QStringLiteral("cloud.example")));
        QVERIFY2(result.has_value(), "discovery must succeed without the rewrite rules");
        QCOMPARE(result->apiBase.toString(),
                 QStringLiteral("https://cloud.example/index.php/apps/social/"));
        QCOMPARE(result->instance.limits.maxCharacters, 5000);
    }

    void discoversStockMastodonFromTheSameBuild()
    {
        MockServer server(MockServer::Flavour::Mastodon43);
        ServerProbe probe(&server);
        const auto result = await(probe.discover(QStringLiteral("cloud.example")));
        QVERIFY(result.has_value());
        QCOMPARE(result->apiBase.toString(), QStringLiteral("https://cloud.example/"));
        QCOMPARE(result->instance.limits.maxCharacters, 500);
    }

    void discoveryFailureReportsWhatItTried()
    {
        MockServer server(MockServer::Flavour::NextcloudNoRewrite);
        ServerProbe probe(&server);
        // A host the mock refuses entirely.
        const auto result = await(probe.discover(QStringLiteral("elsewhere.example")));
        QVERIFY(!result.has_value());
        QVERIFY(!result.error().serverMessage.isEmpty());
    }

    // ---- Capability detection: 02 §3 -------------------------------------

    void unknownCapabilitiesAreTreatedAsAbsent()
    {
        MockServer server(MockServer::Flavour::NoExtensions);
        ServerProbe probe(&server);
        const auto discovered = await(probe.discover(QStringLiteral("cloud.example")));
        QVERIFY(discovered.has_value());
        const auto caps = await(
            probe.detectCapabilities(discovered->apiBase, discovered->instance));
        QVERIFY(caps.has_value());
        QVERIFY(!caps->stories);
        QVERIFY(!caps->collections);
        QVERIFY(!caps->watchPositions);
        QVERIFY(!caps->onlyVideoFilter);
        QVERIFY(!caps->onlyShortFilter);
        // 06 §9 rule 3 — News is hidden rather than broken.
        QVERIFY(!caps->supportsMode(aloha::models::FeedMode::News));
        QVERIFY(caps->supportsMode(aloha::models::FeedMode::Video));
    }

    void nextcloudExtensionsAreDetected()
    {
        MockServer server(MockServer::Flavour::NextcloudRewritten);
        ServerProbe probe(&server);
        const auto discovered = await(probe.discover(QStringLiteral("cloud.example")));
        const auto caps = await(
            probe.detectCapabilities(discovered->apiBase, discovered->instance));
        QVERIFY(caps.has_value());
        QCOMPARE(caps->softwareName, QStringLiteral("nextcloud social"));
        QVERIFY(caps->isNextcloudSocial());
        QVERIFY(caps->stories);
        QVERIFY(caps->collections);
        QVERIFY(caps->watchPositions);
        QVERIFY(caps->onlyVideoFilter);
        QVERIFY(caps->onlyShortFilter);
        QVERIFY(caps->supportsMode(aloha::models::FeedMode::News));
    }

    /// 02 §3 — streaming is probed rather than trusted.
    void advertisedButBrokenStreamingIsNotBelieved()
    {
        MockServer working(MockServer::Flavour::StreamingWorking);
        ServerProbe probeOk(&working);
        const auto ok = await(probeOk.discover(QStringLiteral("cloud.example")));
        const auto okCaps = await(
            probeOk.detectCapabilities(ok->apiBase, ok->instance));
        QVERIFY(okCaps->streamingUrl.has_value());

        MockServer broken(MockServer::Flavour::StreamingBroken);
        ServerProbe probeBad(&broken);
        const auto bad = await(probeBad.discover(QStringLiteral("cloud.example")));
        QVERIFY(bad->instance.streamingApi.has_value());   // the server said yes
        const auto badCaps = await(
            probeBad.detectCapabilities(bad->apiBase, bad->instance));
        QVERIFY2(!badCaps->streamingUrl.has_value(),
                 "a streaming URL whose /health refuses must not be believed");
    }

    void emptyVapidKeyMeansNoPush()
    {
        MockServer server(MockServer::Flavour::NextcloudRewritten);
        ServerProbe probe(&server);
        const auto discovered = await(probe.discover(QStringLiteral("cloud.example")));
        QVERIFY(!discovered->instance.vapidKey.has_value());
    }

    // ---- Wellbeing: the per-user break reminder. 02 §8 -------------------

    void theBreakReminderWriteIsAJsonPatch()
    {
        const Endpoint e = Endpoint::wellbeing::setBreakReminder(45);
        QCOMPARE(e.methodName(), QByteArrayLiteral("PATCH"));
        QCOMPARE(e.path, QStringLiteral("api/v1/social/break_reminder"));
        QCOMPARE(e.contentType, QByteArrayLiteral("application/json"));
        const QJsonObject expected{{QStringLiteral("minutes"), 45}};
        QCOMPARE(QJsonDocument::fromJson(e.body).object(), expected);
        QCOMPARE(Endpoint::wellbeing::breakReminder().methodName(), QByteArrayLiteral("GET"));
        // Under the base, including on a server without the rewrite rules.
        const QUrl base(QStringLiteral("https://cloud.example/index.php/apps/social/"));
        QCOMPARE(e.resolve(base).toString(),
                 QStringLiteral("https://cloud.example/index.php/apps/social/"
                                "api/v1/social/break_reminder"));
    }

    void anAlohaServerStoresTheBreakReminderPerUser()
    {
        MockServer server(MockServer::Flavour::NextcloudNoRewrite);
        ApiClient client;
        client.setNetworkAccessManager(&server);
        client.setApiBase(server.expectedApiBase());

        const auto prefs = await(client.send(Endpoint::instance::preferences()));
        QVERIFY(prefs.has_value());
        QCOMPARE(prefs->object().value(u"wellbeing:break_reminder_minutes").toInt(), 30);

        const auto written = await(client.send(Endpoint::wellbeing::setBreakReminder(45)));
        QVERIFY(written.has_value());
        QCOMPARE(server.lastRequestMethod(), QByteArrayLiteral("PATCH"));
        const QJsonObject sent{{QStringLiteral("minutes"), 45}};
        QCOMPARE(QJsonDocument::fromJson(server.lastRequestBody()).object(), sent);
        QCOMPARE(written->object().value(u"minutes").toInt(), 45);

        const auto read = await(client.send(Endpoint::wellbeing::breakReminder()));
        QCOMPARE(read->object().value(u"minutes").toInt(), 45);

        // Out of range is refused, as the sibling routes do.
        const auto refused = await(client.send(Endpoint::wellbeing::setBreakReminder(2000)));
        QVERIFY(!refused.has_value());
        QCOMPARE(refused.error().httpStatus, 422);
        QCOMPARE(server.breakReminderMinutes(), 45);
    }

    void otherServersHaveNoBreakReminderPreference()
    {
        MockServer server(MockServer::Flavour::Mastodon43);
        ApiClient client;
        client.setNetworkAccessManager(&server);
        client.setApiBase(server.expectedApiBase());
        const auto prefs = await(client.send(Endpoint::instance::preferences()));
        QVERIFY(prefs.has_value());
        QVERIFY(!prefs->object().contains(u"wellbeing:break_reminder_minutes"));
        const auto route = await(client.send(Endpoint::wellbeing::breakReminder()));
        QVERIFY(!route.has_value());
        QCOMPARE(route.error().httpStatus, 404);
    }

    // ---- Client behaviour -------------------------------------------------

    void timelinePagesDecodeAndCarryTheirCursor()
    {
        MockServer server(MockServer::Flavour::NextcloudRewritten);
        ApiClient client;
        client.setNetworkAccessManager(&server);
        client.setApiBase(server.expectedApiBase());

        const auto page = await(client.statuses(Endpoint::timelines::home()));
        QVERIFY(page.has_value());
        QCOMPARE(page->items.size(), 20);
        QCOMPARE(page->decodeFailures, 0);
        QVERIFY(page->next.has_value());
        QCOMPARE(page->items.first().account.username, QStringLiteral("alice"));
    }

    void aMalformedStatusDoesNotFailItsPage()
    {
        MockServer server(MockServer::Flavour::MalformedEntities);
        ApiClient client;
        client.setNetworkAccessManager(&server);
        client.setApiBase(server.expectedApiBase());

        const auto page = await(client.statuses(Endpoint::timelines::home()));
        QVERIFY(page.has_value());
        QCOMPARE(page->items.size(), 19);
        QCOMPARE(page->decodeFailures, 1);
    }

    void emptyAvatarSurvivesTheWholeRoundTrip()
    {
        MockServer server(MockServer::Flavour::NextcloudRewritten);
        ApiClient client;
        client.setNetworkAccessManager(&server);
        client.setApiBase(server.expectedApiBase());
        const auto me = await(client.account(Endpoint::accounts::verifyCredentials()));
        QVERIFY(me.has_value());
        QVERIFY(!me->avatar.has_value());
        QCOMPARE(me->username, QStringLiteral("alice"));
    }

    void rateLimitingSurfacesRetryAfter()
    {
        MockServer server(MockServer::Flavour::RateLimited);
        ApiClient client;
        client.setNetworkAccessManager(&server);
        client.setApiBase(server.expectedApiBase());

        await(client.send(Endpoint::instance::v2()));
        await(client.send(Endpoint::instance::v2()));
        const auto third = await(client.send(Endpoint::instance::v2()));
        QVERIFY(!third.has_value());
        QCOMPARE(third.error().kind, ApiError::Kind::RateLimited);
        QVERIFY(third.error().retryAfter.has_value());
        QVERIFY(third.error().isRetryable());
    }

    void unauthorisedIsReportedOnceAndRequiresReauthentication()
    {
        ApiError e = ApiError::http(401, QStringLiteral("The access token is invalid"));
        QVERIFY(e.requiresReauthentication());
        QVERIFY(!e.isRetryable());
        QCOMPARE(e.serverMessage, QStringLiteral("The access token is invalid"));
    }

    void notFoundSuggestsAReprobe()
    {
        QVERIFY(ApiError::http(404).suggestsReprobe());
        QVERIFY(!ApiError::http(500).suggestsReprobe());
        QVERIFY(ApiError::http(500).isRetryable());
        QVERIFY(!ApiError::http(422).isRetryable());
    }

    void noRequestEverReachesAForeignHost()
    {
        // 06 §3 / 11 §3 — reading a post must not announce the reader to a
        // server they never chose to talk to.
        MockServer server(MockServer::Flavour::NextcloudRewritten);
        ApiClient client;
        client.setNetworkAccessManager(&server);
        client.setApiBase(server.expectedApiBase());
        await(client.statuses(Endpoint::timelines::home()));
        await(client.send(Endpoint::instance::v2()));

        for (const QString& url : server.requestLog()) {
            QVERIFY2(QUrl(url).host() == server.host(),
                     qPrintable(QStringLiteral("unexpected host: %1").arg(url)));
        }
    }


    // ---- The routes added for the feature surfaces ------------------------

    void everyRouteResolvesUnderTheApiBase()
    {
        // 03 §2 — the base ends in '/' and no path begins with one, so
        // resolve() concatenates. A path with a leading slash silently
        // escapes the /index.php/apps/social/ prefix and 404s only on the
        // servers without rewrite rules, which is the worst place to find it.
        const QUrl base(QStringLiteral("https://cloud.example/index.php/apps/social/"));
        const QList<Endpoint> routes{
            Endpoint::timelines::bookmarks(),
            Endpoint::timelines::favourites(),
            Endpoint::timelines::conversations(),
            Endpoint::polls::vote(QStringLiteral("1"), {0}),
            Endpoint::reactions::react(QStringLiteral("1"), QStringLiteral("x")),
            Endpoint::quotes::of(QStringLiteral("1")),
            Endpoint::accounts::followers(QStringLiteral("1")),
            Endpoint::accounts::following(QStringLiteral("1")),
            Endpoint::moderation::blocks(),
            Endpoint::moderation::report(QStringLiteral("1"), {}, {}, false,
                                         QStringLiteral("spam"), {}),
            Endpoint::lists::all(),
            Endpoint::lists::create(QStringLiteral("t"), QStringLiteral("list"), false),
            Endpoint::discovery::trendingTags(),
            Endpoint::discovery::suggestions(20),
            Endpoint::scheduled::all(),
            Endpoint::stories::carousel(),
            Endpoint::misc::followRequests(),
            Endpoint::misc::mediaStatus(QStringLiteral("1")),
            Endpoint::accounts::statuses(QStringLiteral("1"), ProfilePostFilter{}),
            Endpoint::accounts::tagged(QStringLiteral("1")),
            Endpoint::accounts::familiarFollowers({QStringLiteral("1")}),
            Endpoint::accounts::endorsements(),
            Endpoint::accounts::updateCredentials(ProfileUpdate{}),
            Endpoint::accounts::removeAvatar(),
            Endpoint::accounts::note(QStringLiteral("1"), QStringLiteral("x")),
            Endpoint::accounts::endorse(QStringLiteral("1"), true),
            Endpoint::accounts::removeFromFollowers(QStringLiteral("1")),
        };
        for (const Endpoint& route : routes) {
            QVERIFY2(!route.path.startsWith(u'/'),
                     qPrintable(QStringLiteral("leading slash: ") + route.path));
            const QString resolved = route.resolve(base).toString();
            QVERIFY2(resolved.startsWith(base.toString()),
                     qPrintable(QStringLiteral("escaped the base: ") + resolved));
        }
    }

    void pollVotesTravelAsRepeatedFormItems()
    {
        // Mastodon and Nextcloud Social both take choices[] repeated, and a
        // comma-joined value is silently read as a single choice "0,2".
        const Endpoint vote = Endpoint::polls::vote(QStringLiteral("7"), {0, 2});
        QCOMPARE(vote.methodName(), QByteArrayLiteral("POST"));
        const QString body = QString::fromUtf8(vote.body);
        QCOMPARE(body.count(QStringLiteral("choices[]")), 2);
        QVERIFY(body.contains(QStringLiteral("choices[]=0")));
        QVERIFY(body.contains(QStringLiteral("choices[]=2")));
    }

    void ruleIdsRideOnlyWithAViolation()
    {
        const QJsonObject spam = QJsonDocument::fromJson(
            Endpoint::moderation::report(QStringLiteral("1"), {}, QStringLiteral("x"),
                                         false, QStringLiteral("spam"),
                                         {QStringLiteral("3")}).body).object();
        QVERIFY(!spam.contains(u"rule_ids"));

        const QJsonObject violation = QJsonDocument::fromJson(
            Endpoint::moderation::report(QStringLiteral("1"),
                                         {QStringLiteral("9")}, QStringLiteral("x"),
                                         true, QStringLiteral("violation"),
                                         {QStringLiteral("3")}).body).object();
        QCOMPARE(violation.value(u"rule_ids").toArray().size(), 1);
        QCOMPARE(violation.value(u"status_ids").toArray().size(), 1);
        QVERIFY(violation.value(u"forward").toBool());
    }

    void storyDurationIsClampedClientSide()
    {
        // 06 §6 — the promise of the feature is that the thing goes away, so
        // the bounds are enforced here as well as by the server.
        auto durationOf = [](int requested) {
            const QUrlQuery form(QString::fromUtf8(
                Endpoint::stories::create(QStringLiteral("m1"), QString{},
                                          requested).body));
            return form.queryItemValue(QStringLiteral("duration")).toInt();
        };
        QCOMPARE(durationOf(1), 3);
        QCOMPARE(durationOf(5), 5);
        QCOMPARE(durationOf(600), 30);
    }

    void pagingIsClampedToTheServersCap()
    {
        // 02 §4 — the cap is 50 and asking for more is silently clamped by
        // the server, so the request stays honest about what it wants.
        Endpoint endpoint = Endpoint::timelines::bookmarks();
        endpoint.paged(500);
        QCOMPARE(endpoint.query.queryItemValue(QStringLiteral("limit")),
                 QStringLiteral("50"));
    }

    void aPlusInASearchArrivesAsAPlus()
    {
        const QUrl base(QStringLiteral("https://cloud.example/"));
        const QUrl url = Endpoint::misc::search(QStringLiteral("C++ & 1+1=2"), {}, true, 5)
                             .resolve(base);
        // What a server decodes: '+' would be a space.
        const QByteArray raw = url.query(QUrl::FullyEncoded).toLatin1();
        QVERIFY2(raw.contains("q=C%2B%2B%20%26%201%2B1%3D2")
                     || raw.contains("q=C%2B%2B%20%26%201%2B1=2"), raw.constData());
        QVERIFY(!raw.contains('+'));
        QUrlQuery form;
        form.addQueryItem(QStringLiteral("phrase"), QStringLiteral("a+b"));
        Endpoint e;
        e.withFormBody(form);
        QCOMPARE(e.body, QByteArray("phrase=a%2Bb"));
    }

    // ---- 08 §3: the rate limiter -------------------------------------------

    void aRefusalHalvesTheRateForAnHourOnly()
    {
        RateLimiter limiter;
        const QString host = QStringLiteral("e.example");
        const QDateTime start(QDate(2026, 1, 1), QTime(12, 0), QTimeZone::UTC);
        const auto waitWhenEmpty = [&](const QDateTime& at) {
            for (int i = 0; i < 100; ++i) {
                limiter.recordRequest(host, at);
            }
            return limiter.delayFor(host, at).count();
        };
        const qint64 usual = waitWhenEmpty(start);
        limiter.applyRetryAfter(host, std::chrono::seconds(30), start);
        QCOMPARE(limiter.delayFor(host, start).count(), 30000);
        // A second refusal does not halve it again and again.
        limiter.applyRetryAfter(host, std::chrono::seconds(30), start.addSecs(60));
        QCOMPARE(waitWhenEmpty(start.addSecs(600)), usual * 2);
        QCOMPARE(waitWhenEmpty(start.addSecs(2 * 3600)), usual);
    }

    void aLongBreakIsSaidRatherThanWaitedFor()
    {
        MockServer server(MockServer::Flavour::NextcloudRewritten);
        ApiClient client;
        client.setNetworkAccessManager(&server);
        client.setApiBase(server.expectedApiBase());
        QVERIFY(await(client.statuses(Endpoint::timelines::home())).has_value());
        client.rateLimiter().applyRetryAfter(server.expectedApiBase().host(),
                                             std::chrono::seconds(120),
                                             QDateTime::currentDateTimeUtc());
        const auto future = client.statuses(Endpoint::timelines::home());
        QVERIFY2(QTest::qWaitFor([&future] { return future.isFinished(); }, 1000),
                 "the caller must not be left loading for two minutes");
        QVERIFY(!future.result().has_value());
        QCOMPARE(future.result().error().httpStatus, 429);
    }

    // ---- Streaming: 08 §2 -------------------------------------------------

    void theStreamCarriesEditsAndDeletionsAndComesBack()
    {
        QWebSocketServer server(QStringLiteral("stream"), QWebSocketServer::NonSecureMode);
        QVERIFY(server.listen(QHostAddress::LocalHost));
        QList<QWebSocket*> sockets;
        connect(&server, &QWebSocketServer::newConnection, this, [&] {
            sockets.append(server.nextPendingConnection());
        });
        StreamingClient streaming;
        aloha::models::ServerCapabilities capabilities;
        const QUrl base(QStringLiteral("http://127.0.0.1:%1/").arg(server.serverPort()));
        capabilities.streamingUrl = base;
        streaming.configure(capabilities, QStringLiteral("token"), base);
        streaming.start();
        QTRY_VERIFY(streaming.connected());
        QTRY_COMPARE(sockets.size(), 1);

        QSignalSpy updated(&streaming, &StreamingClient::statusUpdated);
        QSignalSpy deleted(&streaming, &StreamingClient::statusDeleted);
        sockets.first()->sendTextMessage(QStringLiteral(
            "{\"stream\":[\"user\"],\"event\":\"status.update\","
            "\"payload\":\"{\\\"id\\\":\\\"7\\\"}\"}"));
        sockets.first()->sendTextMessage(QStringLiteral(
            "{\"stream\":[\"user\"],\"event\":\"delete\",\"payload\":\"8\"}"));
        QTRY_COMPARE(updated.size(), 1);
        QCOMPARE(updated.first().at(1).toByteArray(), QByteArray("{\"id\":\"7\"}"));
        QTRY_COMPARE(deleted.size(), 1);
        QCOMPARE(deleted.first().at(1).toString(), QStringLiteral("8"));

        streaming.restart();
        QTRY_COMPARE(sockets.size(), 2);
        QTRY_VERIFY(streaming.connected());
        streaming.stop();
        qDeleteAll(sockets);
    }

    void aServerWithoutStreamingIsUnavailableAndSilent()
    {
        // This is the expected state against Nextcloud Social, which returns
        // an empty `urls` object precisely so a client stops asking. Nothing
        // must be scheduled, and nothing must be reported as an error.
        StreamingClient streaming;
        aloha::models::ServerCapabilities capabilities;   // no streamingUrl
        streaming.configure(capabilities, QStringLiteral("token"), QUrl(QStringLiteral("https://cloud.example/")));
        QVERIFY(streaming.unavailable());
        QVERIFY(!streaming.connected());

        streaming.start();
        QVERIFY(streaming.unavailable());
        // The wording matters: this is not an error and is never shown as one.
        QVERIFY(!streaming.stateText().isEmpty());
        QVERIFY(!streaming.stateText().contains(QStringLiteral("error"),
                                                Qt::CaseInsensitive));
    }

    void anEmptyStreamingUrlCountsAsAbsent()
    {
        // instance.urls.streaming_api == "" is how the absence is spelled on
        // the wire, and an empty QUrl is not the same as no QUrl.
        StreamingClient streaming;
        aloha::models::ServerCapabilities capabilities;
        capabilities.streamingUrl = QUrl();
        streaming.configure(capabilities, QStringLiteral("token"), QUrl(QStringLiteral("https://cloud.example/")));
        streaming.start();
        QVERIFY(streaming.unavailable());
    }

    void backoffIsExponentialAndCapped()
    {
        // A server that is down gets one attempt a minute from each client,
        // not one a second from all of them.
        QCOMPARE(StreamingClient::backoffFor(0).count(), 1000);
        QCOMPARE(StreamingClient::backoffFor(1).count(), 2000);
        QCOMPARE(StreamingClient::backoffFor(4).count(), 16000);
        QCOMPARE(StreamingClient::backoffFor(20).count(), 60000);
        QCOMPARE(StreamingClient::backoffFor(-5).count(), 1000);
    }

    void streamNamesMatchTheWireProtocol()
    {
        QCOMPARE(StreamingClient::streamName(StreamingClient::Stream::User),
                 QStringLiteral("user"));
        QCOMPARE(StreamingClient::streamName(
                     StreamingClient::Stream::UserNotification),
                 QStringLiteral("user:notification"));
        QCOMPARE(StreamingClient::streamName(StreamingClient::Stream::PublicLocal),
                 QStringLiteral("public:local"));
    }

    // ---- Media upload: 07 §4 ----------------------------------------------

    void aMissingFileIsRefusedBeforeTheNetwork()
    {
        MediaUploader uploader(nullptr);
        QVERIFY(!uploader.rejectionReason(
                            QUrl::fromLocalFile(QStringLiteral("/nope.png")))
                     .isEmpty());
    }

    void aFileOverTheServersLimitIsRefusedWithBothNumbers()
    {
        QTemporaryFile file;
        QVERIFY(file.open());
        file.write(QByteArray(4096, 'x'));
        file.flush();

        ApiClient client;
        MediaUploader uploader(&client);
        aloha::models::ServerLimits limits;
        limits.imageSizeLimit = 1024;
        uploader.setLimits(limits);

        // The file has no extension, so it is judged by the image limit.
        const QString reason =
            uploader.rejectionReason(QUrl::fromLocalFile(file.fileName()));
        QVERIFY(!reason.isEmpty());
        // Both sizes, because "too large" without a number is unactionable.
        QVERIFY(reason.contains(QStringLiteral("kB")));
    }

    void anUnsupportedTypeIsRefusedOnlyWhenTheServerSaidWhatItTakes()
    {
        QTemporaryFile file(QDir::tempPath() + QStringLiteral("/XXXXXX.png"));
        QVERIFY(file.open());
        file.write(QByteArray(16, 'x'));
        file.flush();

        ApiClient client;
        MediaUploader uploader(&client);

        // 02 §3 — an empty list means the server did not say, and a
        // capability that cannot be determined is treated as absent: we send
        // it and let the server judge.
        aloha::models::ServerLimits silent;
        uploader.setLimits(silent);
        QVERIFY(uploader.rejectionReason(QUrl::fromLocalFile(file.fileName()))
                    .isEmpty());

        aloha::models::ServerLimits picky;
        picky.supportedMimeTypes = {QStringLiteral("image/jpeg")};
        uploader.setLimits(picky);
        QVERIFY(!uploader.rejectionReason(QUrl::fromLocalFile(file.fileName()))
                     .isEmpty());
    }

    void uploadingWithoutATokenFailsRatherThanSilentlyDoingNothing()
    {
        ApiClient client;
        MediaUploader uploader(&client);
        QSignalSpy failures(&uploader, &MediaUploader::failed);
        QCOMPARE(uploader.upload(QUrl::fromLocalFile(QStringLiteral("/nope.png")), {}),
                 0);
        QCOMPARE(failures.count(), 1);
    }

    void mimeTypesComeFromTheSuffix()
    {
        QCOMPARE(MediaUploader::mimeTypeFor(QStringLiteral("cat.png")),
                 QStringLiteral("image/png"));
        QCOMPARE(MediaUploader::mimeTypeFor(QStringLiteral("clip.mp4")),
                 QStringLiteral("video/mp4"));
        // Unknown falls back rather than throwing: the server re-sniffs and
        // a 422 with its own message is the right failure.
        QCOMPARE(MediaUploader::mimeTypeFor(QStringLiteral("thing.qqq")),
                 QStringLiteral("application/octet-stream"));
    }

    void idempotencyKeyTravelsAsAHeaderNotAQueryItem()
    {
        MockServer server(MockServer::Flavour::NextcloudRewritten);
        ApiClient client;
        client.setNetworkAccessManager(&server);
        client.setApiBase(server.expectedApiBase());

        QJsonObject payload;
        payload[u"status"] = QStringLiteral("hello");
        await(client.send(Endpoint::statuses::create(
            payload, QStringLiteral("11111111-2222-3333-4444-555555555555"))));

        QVERIFY(!server.requestLog().isEmpty());
        for (const QString& url : server.requestLog()) {
            QVERIFY2(!url.contains(QStringLiteral("__idempotency")),
                     "the idempotency marker must be stripped from the URL");
        }
    }
    // ---- Batch 5: profiles (G58, G59, G61) --------------------------------

    void profileTabsAskForTheirOwnSlice()
    {
        const auto query = [](const Endpoint& e) { return e.query; };
        ProfilePostFilter posts;
        posts.excludeReblogs = true;
        posts.tagged = QStringLiteral("cats");
        QUrlQuery q = query(Endpoint::accounts::statuses(QStringLiteral("7"), posts));
        QCOMPARE(q.queryItemValue(QStringLiteral("exclude_replies")), QStringLiteral("true"));
        QCOMPARE(q.queryItemValue(QStringLiteral("exclude_reblogs")), QStringLiteral("true"));
        QCOMPARE(q.queryItemValue(QStringLiteral("tagged")), QStringLiteral("cats"));
        QVERIFY(!q.hasQueryItem(QStringLiteral("only_media")));

        ProfilePostFilter videos;
        videos.mediaType = QStringLiteral("video");
        q = query(Endpoint::accounts::statuses(QStringLiteral("7"), videos));
        QCOMPARE(q.queryItemValue(QStringLiteral("only_media")), QStringLiteral("true"));
        QCOMPARE(q.queryItemValue(QStringLiteral("media_type")), QStringLiteral("video"));

        ProfilePostFilter pinned;
        pinned.pinned = true;
        q = query(Endpoint::accounts::statuses(QStringLiteral("7"), pinned));
        QCOMPARE(q.queryItemValue(QStringLiteral("pinned")), QStringLiteral("true"));
        // A pinned reply is still pinned.
        QVERIFY(!q.hasQueryItem(QStringLiteral("exclude_replies")));

        QCOMPARE(Endpoint::accounts::tagged(QStringLiteral("7")).path,
                 QStringLiteral("api/v1.1/accounts/7/tagged"));
        const Endpoint familiar = Endpoint::accounts::familiarFollowers({QStringLiteral("7")});
        QCOMPARE(familiar.path, QStringLiteral("api/v1/accounts/familiar_followers"));
        QCOMPARE(familiar.query.allQueryItemValues(QStringLiteral("id[]")),
                 QStringList{QStringLiteral("7")});
        QCOMPARE(Endpoint::accounts::endorsements().path, QStringLiteral("api/v1/endorsements"));
        QCOMPARE(Endpoint::accounts::removeAvatar().methodName(), QByteArray("DELETE"));
        QCOMPARE(Endpoint::accounts::removeHeader().path, QStringLiteral("api/v1/profile/header"));
    }

    void aProfileSaveIsMultipartWithOnlyWhatChanged()
    {
        MockServer server(MockServer::Flavour::NextcloudNoRewrite);
        ApiClient client;
        client.setNetworkAccessManager(&server);
        client.setApiBase(server.expectedApiBase());

        ProfileUpdate update;
        update.note = QStringLiteral("New bio, with \"quotes\"");
        update.fields = QList<ProfileUpdate::Field>{{QStringLiteral("Pronouns"),
                                                     QStringLiteral("she/her")}};
        update.previousFieldCount = 2;
        update.locked = true;
        update.privacy = QStringLiteral("unlisted");
        update.avatar = ProfileImage{QByteArray("\x89PNG\r\n--not-a-boundary", 21),
                                     QStringLiteral("avatar.png"), QStringLiteral("image/png")};
        const Endpoint e = Endpoint::accounts::updateCredentials(update);
        QCOMPARE(e.methodName(), QByteArray("PATCH"));
        QVERIFY(e.contentType.startsWith("multipart/form-data; boundary="));
        const auto r = await(client.send(e));
        QVERIFY2(r.has_value(), qPrintable(r ? QString() : r.error().toString()));

        const auto parts = server.lastProfileUpdate();
        QCOMPARE(parts.value(QStringLiteral("note")), QByteArray("New bio, with \"quotes\""));
        QCOMPARE(parts.value(QStringLiteral("fields_attributes[0][name]")), QByteArray("Pronouns"));
        QCOMPARE(parts.value(QStringLiteral("fields_attributes[0][value]")), QByteArray("she/her"));
        // The second field the profile had is dropped by sending it empty.
        QVERIFY(parts.contains(QStringLiteral("fields_attributes[1][name]")));
        QCOMPARE(parts.value(QStringLiteral("fields_attributes[1][name]")), QByteArray());
        QCOMPARE(parts.value(QStringLiteral("locked")), QByteArray("true"));
        QCOMPARE(parts.value(QStringLiteral("source[privacy]")), QByteArray("unlisted"));
        QCOMPARE(parts.value(QStringLiteral("avatar")), update.avatar->data);
        QCOMPARE(parts.value(QStringLiteral("avatar@filename")), QByteArray("avatar.png"));
        QCOMPARE(parts.value(QStringLiteral("avatar@type")), QByteArray("image/png"));
        // Nothing that did not change was sent.
        QVERIFY(!parts.contains(QStringLiteral("display_name")));
        QVERIFY(!parts.contains(QStringLiteral("bot")));
        QVERIFY(!parts.contains(QStringLiteral("header")));

        QCOMPARE(server.profile().value(u"locked").toBool(), true);
        QCOMPARE(server.profile().value(u"source").toObject().value(u"note").toString(),
                 QStringLiteral("New bio, with \"quotes\""));

        ProfileUpdate empty;
        QVERIFY(empty.isEmpty());
        QVERIFY(!update.isEmpty());
        ProfileUpdate named;
        named.displayName = QStringLiteral("A");
        QVERIFY(named.withoutIdentity().isEmpty());
    }
};

QTEST_MAIN(TestNetwork)
#include "tst_Network.moc"

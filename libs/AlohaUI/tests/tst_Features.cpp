// SPDX-License-Identifier: GPL-3.0-or-later
// Batches 7–13: the logic under the newer features — the .ics an event
// becomes, the event a row shows, the picture cache, the appearance and
// per-account settings, and the Nextcloud Assistant's round trip.
#include "aloha/design/DesignTokens.h"
#include "aloha/network/testing/MockServer.h"
#include "aloha/platform/CredentialStore.h"
#include "aloha/ui/AboutInfo.h"
#include "aloha/ui/EventCalendar.h"
#include "aloha/ui/ImageCache.h"
#include "aloha/ui/NextcloudConnection.h"
#include "aloha/ui/SettingsController.h"
#include "aloha/ui/SearchController.h"
#include "aloha/ui/TimelineModel.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QUrlQuery>

using namespace aloha;
using network::testing::MockServer;

class FeaturesTest : public QObject {
    Q_OBJECT
    QTemporaryDir settingsDir_;

    static models::Status eventPost()
    {
        models::Status s;
        s.id = QStringLiteral("e1");
        s.uri = QStringLiteral("https://events.example/e/1");
        s.url = QUrl(QStringLiteral("https://events.example/@club/1"));
        s.account.id = QStringLiteral("9");
        s.account.username = QStringLiteral("club");
        s.account.acct = QStringLiteral("club@events.example");
        models::StatusEvent e;
        e.name = QStringLiteral("Repair café; bring tools, cables");
        e.start = QDateTime(QDate(2026, 12, 20), QTime(14, 0), QTimeZone::UTC);
        e.end = QDateTime(QDate(2026, 12, 20), QTime(17, 30), QTimeZone::UTC);
        e.location = QStringLiteral("Library\nMain Street 4");
        e.status = QStringLiteral("tentative");
        s.event = e;
        return s;
    }

private Q_SLOTS:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("AlohaTests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_AlohaFeatures"));
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDir_.path());
    }
    void init() { QSettings().clear(); }

    // ---- G73 — late search replies belong only to their request ----------

    void searchDropsObsoleteReplies_data()
    {
        QTest::addColumn<QString>("change");
        QTest::newRow("scope") << QStringLiteral("scope");
        QTest::newRow("query-cycle") << QStringLiteral("cycle");
        QTest::newRow("account") << QStringLiteral("account");
    }

    void searchDropsObsoleteReplies()
    {
        QFETCH(QString, change);
        MockServer server(MockServer::Flavour::NextcloudRewritten);
        network::ApiClient client;
        client.setApiBase(server.expectedApiBase());
        client.setNetworkAccessManager(&server);
        ui::SearchController search;
        search.setClient(&client);
        search.setAccount(QStringLiteral("first"), false);

        const QString path = QStringLiteral("/api/v2/search");
        // Hold the original all-scope reply (account 1 and three posts).
        server.setSilent(path);
        search.setQuery(QStringLiteral("fediverse"));
        search.searchNow();
        QTRY_COMPARE(server.requestsTo("GET", path).size(), 1);
        QVERIFY(search.searching());

        // Permit new replies without releasing the original one.
        server.setSilent(QStringLiteral("/never-requested"));
        server.answerNext("GET", path, 200,
                          R"({"accounts":[{"id":"88","username":"new"}],"hashtags":[],"statuses":[]})");
        if (change == QLatin1String("scope")) {
            search.setScope(QStringLiteral("accounts"));
        } else if (change == QLatin1String("cycle")) {
            search.setQuery(QStringLiteral("other"));
            search.setQuery(QStringLiteral("fediverse"));
            search.searchNow();
        } else {
            search.setAccount(QStringLiteral("second"), false);
            search.setQuery(QStringLiteral("fediverse"));
            search.searchNow();
        }
        QTRY_COMPARE(server.requestsTo("GET", path).size(), 2);
        QTRY_VERIFY(!search.searching());
        QCOMPARE(search.accounts()->rowCount(), 1);
        QCOMPARE(search.accounts()->accountIdAt(0), QStringLiteral("88"));
        QCOMPARE(search.statuses()->rowCount(), 0);

        server.setSilent({});
        QTest::qWait(50); // deliver the held reply and its continuation
        QCOMPARE(search.accounts()->rowCount(), 1);
        QCOMPARE(search.accounts()->accountIdAt(0), QStringLiteral("88"));
        QCOMPARE(search.statuses()->rowCount(), 0);
        QVERIFY(!search.searching());
        QVERIFY(search.error().isEmpty());
    }

    void searchDoesNotShowOldResultsDuringDebounce()
    {
        MockServer server(MockServer::Flavour::NextcloudRewritten);
        network::ApiClient client;
        client.setApiBase(server.expectedApiBase());
        client.setNetworkAccessManager(&server);
        ui::SearchController search;
        search.setClient(&client);

        const QString path = QStringLiteral("/api/v2/search");
        server.setSilent(path);
        search.setQuery(QStringLiteral("old"));
        search.searchNow();
        QTRY_COMPARE(server.requestsTo("GET", path).size(), 1);

        search.setQuery(QStringLiteral("new"));
        server.setSilent({});
        QCoreApplication::processEvents();
        QVERIFY(!search.hasResults());
        QVERIFY(search.searching());
        QCOMPARE(server.requestsTo("GET", path).size(), 1);

        // A new query must request page one, not inherit the old page state.
        server.answerNext("GET", path, 200,
                          R"({"accounts":[],"hashtags":[],"statuses":[]})");
        search.searchNow();
        QTRY_COMPARE(server.requestsTo("GET", path).size(), 2);
        QTRY_VERIFY(!search.searching());
        QVERIFY(!search.hasResults());
    }

    void searchPaginationCannotAppendToANewScope()
    {
        MockServer server(MockServer::Flavour::NextcloudRewritten);
        network::ApiClient client;
        client.setApiBase(server.expectedApiBase());
        client.setNetworkAccessManager(&server);
        ui::SearchController search;
        search.setClient(&client);
        search.setScope(QStringLiteral("accounts"));

        const QString path = QStringLiteral("/api/v2/search");
        QJsonArray page;
        for (int i = 0; i < 20; ++i) {
            page.append(QJsonObject{{QStringLiteral("id"), QString::number(100 + i)},
                                    {QStringLiteral("username"), QStringLiteral("person%1").arg(i)}});
        }
        const QJsonObject first{{QStringLiteral("accounts"), page}};
        server.answerNext("GET", path, 200, QJsonDocument(first).toJson());
        search.setQuery(QStringLiteral("fediverse"));
        search.searchNow();
        QTRY_VERIFY(search.canLoadMore());

        // Request the second accounts page while it is still the active scope.
        server.setSilent(path);
        search.loadMore();
        QTRY_COMPARE(server.requestsTo("GET", path).size(), 2);
        const QUrlQuery pagination(server.requestsTo("GET", path).last().url);
        QCOMPARE(pagination.queryItemValue(QStringLiteral("offset")), QStringLiteral("20"));
        QVERIFY(search.searching());

        // A later Posts search returns nothing. The old accounts page also
        // contains three statuses in this mock, and must not append them.
        server.setSilent(QStringLiteral("/never-requested"));
        server.answerNext("GET", path, 200,
                          R"({"accounts":[],"hashtags":[],"statuses":[]})");
        search.setScope(QStringLiteral("statuses"));
        QTRY_COMPARE(server.requestsTo("GET", path).size(), 3);
        QTRY_VERIFY(!search.searching());
        QVERIFY(!search.hasResults());
        server.setSilent({});
        QTest::qWait(50);
        QVERIFY(!search.hasResults());
        QVERIFY(!search.canLoadMore());
        QVERIFY(!search.searching());
    }

    // ---- G44 — events ------------------------------------------------------

    void anEventBecomesAnICalendarFile()
    {
        const QString ics = ui::eventCalendar(eventPost());
        QVERIFY(ics.startsWith(QStringLiteral("BEGIN:VCALENDAR\r\n")));
        QVERIFY(ics.endsWith(QStringLiteral("END:VCALENDAR\r\n")));
        QVERIFY(!ics.contains(QRegularExpression(QStringLiteral("[^\r]\n"))));   // CRLF only
        QVERIFY(ics.contains(QStringLiteral("\r\nUID:https://events.example/e/1\r\n")));
        QVERIFY(ics.contains(QStringLiteral("\r\nDTSTART:20261220T140000Z\r\n")));
        QVERIFY(ics.contains(QStringLiteral("\r\nDTEND:20261220T173000Z\r\n")));
        QVERIFY(ics.contains(QStringLiteral("\r\nSUMMARY:Repair café\\; bring tools\\, cables\r\n")));
        QVERIFY(ics.contains(QStringLiteral("\r\nLOCATION:Library\\nMain Street 4\r\n")));
        QVERIFY(ics.contains(QStringLiteral("\r\nURL:https://events.example/@club/1\r\n")));
        QVERIFY(ics.contains(QStringLiteral("\r\nSTATUS:TENTATIVE\r\n")));
    }

    void aPostWithoutAnEventHasNoCalendar()
    {
        models::Status plain = eventPost();
        plain.event.reset();
        QVERIFY(ui::eventCalendar(plain).isEmpty());
    }

    void aRowShowsItsEvent()
    {
        ui::TimelineModel model;
        // Relative to today: "over" is decided against the clock.
        models::Status next = eventPost();
        next.event->start = QDateTime::currentDateTimeUtc().addDays(2);
        next.event->end = next.event->start->addSecs(3600);
        models::Status past = eventPost();
        past.id = QStringLiteral("e2");
        past.event->start = QDateTime::currentDateTimeUtc().addDays(-2);
        past.event->end = past.event->start->addSecs(3600);
        past.event->status = QStringLiteral("cancelled");
        model.setStatuses({next, past});
        const QVariantMap upcoming = model.data(model.index(0), ui::TimelineModel::EventRole).toMap();
        QCOMPARE(upcoming.value(QStringLiteral("name")).toString(), QStringLiteral("Repair café; bring tools, cables"));
        QCOMPARE(upcoming.value(QStringLiteral("status")).toString(), QStringLiteral("tentative"));
        QVERIFY(!upcoming.value(QStringLiteral("when")).toString().isEmpty());
        QVERIFY(!upcoming.value(QStringLiteral("over")).toBool());
        const QVariantMap over = model.data(model.index(1), ui::TimelineModel::EventRole).toMap();
        QVERIFY(over.value(QStringLiteral("over")).toBool());
        QCOMPARE(over.value(QStringLiteral("status")).toString(), QStringLiteral("cancelled"));
    }

    // ---- G85 — the licence notices ----------------------------------------

    void theNoticesNameTheLicenceTheLibraryHas()
    {
        int asked = 0;
        const ui::AboutInfo about([&asked] {
            ++asked;
            return QList<ui::AboutInfo::Library>{
                {QStringLiteral("libmpv"), QStringLiteral("v0.42.0"), QStringLiteral("GPL-2.0-or-later")},
                {QStringLiteral("FFmpeg"), QStringLiteral("9.1"), QStringLiteral("LGPL-2.1-or-later")}};
        });
        QCOMPARE(asked, 0);   // starting the video library is not free
        const QVariantList rows = about.components();
        QCOMPARE(about.components().size(), rows.size());
        QCOMPARE(asked, 1);
        QCOMPARE(rows.size(), 5);
        const QVariantMap openssl = rows.at(2).toMap();
        QCOMPARE(openssl.value(QStringLiteral("name")).toString(), QStringLiteral("OpenSSL"));
        QVERIFY(!openssl.value(QStringLiteral("version")).toString().isEmpty());
        QCOMPARE(openssl.value(QStringLiteral("file")).toString(), QStringLiteral("Apache-2.0.txt"));
        const QVariantMap mpv = rows.at(3).toMap();
        QCOMPARE(mpv.value(QStringLiteral("licence")).toString(), QStringLiteral("GPL-2.0-or-later"));
        QCOMPARE(mpv.value(QStringLiteral("file")).toString(), QStringLiteral("GPL-3.0-or-later.txt"));
        QCOMPARE(rows.at(4).toMap().value(QStringLiteral("file")).toString(),
                 QStringLiteral("LGPL-2.1-or-later.txt"));
    }

    // ---- G84 — the picture cache ------------------------------------------

    void thePictureCacheIsMeasuredAndCleared()
    {
        const QString dir = ui::ImageCacheFactory::directory();
        QVERIFY(dir.endsWith(QStringLiteral("/images")));
        QVERIFY(QDir().mkpath(dir + QStringLiteral("/data8/x")));
        QFile f(dir + QStringLiteral("/data8/x/picture"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(QByteArray(4096, 'x'));
        f.close();
        QVERIFY(ui::ImageCacheFactory::size() >= 4096);
        ui::ImageCacheFactory::clear();
        QCOMPARE(ui::ImageCacheFactory::size(), 0);
    }

    // ---- G81, G113, G42, G10, G26 — settings -------------------------------

    void theThemeReachesTheTokensAndUnknownOnesAreRefused()
    {
        design::DesignTokens tokens;
        ui::SettingsController settings(&tokens);
        settings.setThemeVariant(QStringLiteral("highContrast"));
        QCOMPARE(tokens.variantName(), QStringLiteral("highContrast"));
        settings.setThemeVariant(QStringLiteral("neon"));
        QCOMPARE(settings.themeVariant(), QStringLiteral("highContrast"));
        settings.setDensity(QStringLiteral("cramped"));
        QCOMPARE(settings.density(), QStringLiteral("comfortable"));
        settings.setDensity(QStringLiteral("compact"));
        settings.setReadingWidth(QStringLiteral("wide"));

        // Kept for the next start.
        ui::SettingsController again(&tokens);
        QCOMPARE(again.themeVariant(), QStringLiteral("highContrast"));
        QCOMPARE(again.density(), QStringLiteral("compact"));
        QCOMPARE(again.readingWidth(), QStringLiteral("wide"));
    }

    void showTheNumbersTellsTheSessionOnlyWhenThePersonChangesIt()
    {
        ui::SettingsController settings(nullptr);
        QVERIFY(!settings.showCounts());   // off until asked for
        QSignalSpy edited(&settings, &ui::SettingsController::showCountsEdited);
        settings.setShowCounts(true);
        settings.setShowCounts(true);   // no change, no word
        QCOMPARE(edited.count(), 1);
        QCOMPARE(edited.front().front().toBool(), true);
        // Somebody who chose keeps their choice.
        QVERIFY(ui::SettingsController(nullptr).showCounts());
    }

    void serverNumbersAreCachedPerAccountAndFocusDoesNotChangeTheChoice()
    {
        models::ServerCapabilities nc;
        nc.softwareName = QStringLiteral("nextcloud social");
        ui::SettingsController settings(nullptr);
        settings.setShowCounts(true);  // the existing device-only choice
        settings.setAccountId(QStringLiteral("alice"));
        settings.setCapabilities(nc);
        QVERIFY(!settings.showCounts());
        settings.adoptShowCounts(true);
        settings.setFocus(true);
        QVERIFY(!settings.showCounts());
        QVERIFY(settings.showCountsPreference());
        settings.setAccountId(QStringLiteral("bob"));
        QVERIFY(!settings.showCountsPreference());
        settings.setFocus(false);
        QVERIFY(!settings.showCounts());
        settings.setAccountId(QStringLiteral("alice"));
        QVERIFY(settings.showCounts());
        ui::SettingsController again(nullptr);
        again.setAccountId(QStringLiteral("alice"));
        again.setCapabilities(nc);
        QVERIFY(again.showCounts());
        again.setAccountId(QStringLiteral("bob"));
        QVERIFY(!again.showCounts());
        again.setCapabilities({});
        QVERIFY(again.showCounts());  // non-Nextcloud keeps device appearance
    }

    void pinnedFeedsAndThePlaceArePerAccount()
    {
        ui::SettingsController settings(nullptr);
        settings.setAccountId(QStringLiteral("a1"));
        const QVariantList pinned{QVariantMap{{QStringLiteral("kind"), QStringLiteral("tag")},
                                              {QStringLiteral("id"), QStringLiteral("photography")},
                                              {QStringLiteral("title"), QStringLiteral("#photography")},
                                              {QStringLiteral("any"), QStringList{QStringLiteral("film")}}}};
        settings.setPinnedFeeds(pinned);
        settings.setPlace(QStringLiteral("mode"), 2);
        QCOMPARE(settings.pinnedFeeds().size(), 1);
        QCOMPARE(settings.pinnedFeeds().front().toMap().value(QStringLiteral("any")).toList().front().toString(),
                 QStringLiteral("film"));

        settings.setAccountId(QStringLiteral("a2"));
        QVERIFY(settings.pinnedFeeds().isEmpty());
        QVERIFY(!settings.place(QStringLiteral("mode")).isValid());

        settings.setAccountId(QStringLiteral("a1"));
        QCOMPARE(settings.place(QStringLiteral("mode")).toInt(), 2);
    }

    // ---- G97–G99 — the Nextcloud Assistant ----------------------------------

    void theAssistantIsAskedOnlyWhenSwitchedOnAndAnswers()
    {
        MockServer server(MockServer::Flavour::NextcloudRewritten);
        platform::MemoryCredentialStore credentials;
        platform::CredentialStore::setOverride(&credentials);
        const QJsonObject stored{{QStringLiteral("server"), QStringLiteral("https://cloud.example/")},
                                 {QStringLiteral("loginName"), QStringLiteral("alice")},
                                 {QStringLiteral("appPassword"), QStringLiteral("app-password")}};
        credentials.store(QStringLiteral("com.nextcloud.AlohaSocial.nextcloud"), QStringLiteral("a1"),
                          QString::fromUtf8(QJsonDocument(stored).toJson(QJsonDocument::Compact)));

        ui::NextcloudConnection nc(&server);
        nc.setAccount(QStringLiteral("a1"), QUrl(QStringLiteral("https://cloud.example/")), nullptr);
        QVERIFY(nc.connected());
        // Off by default: nothing is asked of the server, nothing offered.
        QTest::qWait(50);
        QCOMPARE(server.requestsTo("GET", QStringLiteral("/taskprocessing/tasktypes")).size(), 0);
        QVERIFY(!nc.assistantCan(QStringLiteral("core:text2text:summary")));

        nc.setAssistantEnabled(true);
        QTRY_VERIFY(nc.assistantCan(QStringLiteral("core:text2text:summary")));
        QCOMPARE(nc.toneChoices().size(), 1);
        QVERIFY(!nc.assistantCan(QStringLiteral("core:analyze-images")));

        QSignalSpy finished(&nc, &ui::NextcloudConnection::assistantFinished);
        const int request = nc.runAssistant(QStringLiteral("core:text2text:summary"), QStringLiteral("Long thread"));
        QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 6000);
        QCOMPARE(finished.front().at(0).toInt(), request);
        QVERIFY(finished.front().at(1).toBool());
        QCOMPARE(finished.front().at(2).toString(), QStringLiteral("A short summary."));

        const auto scheduled = server.requestsTo("POST", QStringLiteral("/taskprocessing/schedule"));
        QCOMPARE(scheduled.size(), 1);
        const QJsonObject body = QJsonDocument::fromJson(scheduled.front().body).object();
        QCOMPARE(body.value(u"type").toString(), QStringLiteral("core:text2text:summary"));
        QCOMPARE(body.value(u"appId").toString(), QStringLiteral("aloha-social"));
        QCOMPARE(body.value(u"input").toObject().value(u"input").toString(), QStringLiteral("Long thread"));
        QCOMPARE(scheduled.front().authorization, QByteArray("Basic " + QByteArray("alice:app-password").toBase64()));

        // A task the server does not offer fails at once, unasked.
        const int refused = nc.runAssistant(QStringLiteral("core:analyze-images"), QStringLiteral("x"));
        QTRY_COMPARE(finished.count(), 2);
        QCOMPARE(finished.at(1).at(0).toInt(), refused);
        QVERIFY(!finished.at(1).at(1).toBool());
        QCOMPARE(server.requestsTo("POST", QStringLiteral("/taskprocessing/schedule")).size(), 1);

        platform::CredentialStore::setOverride(nullptr);
    }
};

QTEST_GUILESS_MAIN(FeaturesTest)
#include "tst_Features.moc"

// SPDX-License-Identifier: GPL-3.0-or-later
// The real pages, run without a screen against the mock server: every page
// for Nextcloud Social's own features is brought up as a person would, and a
// QML warning, or a page that stays empty, fails. The controllers are tested
// on their own; what is tested here is that the page asks them and draws
// what comes back.
//
// ALOHA_SHOTS=<folder> keeps a picture of each page.

#include <QApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QtQml/qqmlextensionplugin.h>

#include "directory/DirectoryFixtures.h"

#include "aloha/design/DesignTokens.h"
#include "aloha/media/BlurHashProvider.h"
#include "aloha/media/MpvPlayer.h"
#include "aloha/network/testing/MockServer.h"
#include "aloha/platform/CredentialStore.h"
#include "aloha/platform/MenuBar.h"
#include "aloha/platform/SystemLook.h"
#include "aloha/store/AccountRepository.h"
#include "aloha/store/Database.h"
#include "aloha/ui/AboutInfo.h"
#include "aloha/ui/ChromeBridge.h"
#include "aloha/ui/ComposerController.h"
#include "aloha/ui/DesktopController.h"
#include "aloha/ui/ForYou.h"
#include "aloha/ui/IconProvider.h"
#include "aloha/ui/MediaActions.h"
#include "aloha/ui/NotificationModel.h"
#include "aloha/ui/RoundImageProvider.h"
#include "aloha/ui/ServerPages.h"
#include "aloha/ui/SessionController.h"
#include "aloha/ui/StylePalette.h"
#include "aloha/ui/ThreadModel.h"
#include "aloha/ui/TimelineModel.h"
#include "aloha/ui/UpdateChecker.h"

Q_IMPORT_QML_PLUGIN(AlohaStylePlugin)

using namespace aloha;
using namespace aloha::ui;
using network::testing::MockServer;

namespace {

QStringList* warnings = nullptr;
QtMessageHandler previous = nullptr;

void collect(QtMsgType type, const QMessageLogContext& context, const QString& text)
{
    if (warnings != nullptr && type != QtDebugMsg && type != QtInfoMsg && text.contains(QLatin1String(".qml"))) {
        const QString said = text.section(u'/', -1);
        if (!warnings->contains(said)) {
            warnings->append(said);
        }
    }
    previous(type, context, text);
}

}  // namespace

class TestPages : public QObject {
    Q_OBJECT

private:
    // What the app holds (app/main.cpp), in the order it has to go in.
    struct App {
        TimelineModel timeline;
        ThreadModel thread;
        ComposerController composer;
        NotificationModel notifications;
        design::DesignTokens tokens;
        std::unique_ptr<SessionController> session;
        std::unique_ptr<DesktopController> desktop;
        std::unique_ptr<MediaActions> media;
        platform::MenuBar menu;
        ChromeBridge chrome;
        AboutInfo about;
        UpdateChecker updates{false, QStringLiteral("0.1.0")};   // asks nobody
        std::unique_ptr<QQmlApplicationEngine> engine;
    };

    QTemporaryDir dir_;
    QStringList warnings_;
    QList<QUrl> browser_;
    std::unique_ptr<platform::MemoryCredentialStore> credentials_;
    std::unique_ptr<MockServer> server_;
    std::unique_ptr<App> app_;

    static void removeCache()
    {
        for (const char* suffix : {"", "-wal", "-shm"}) {
            QFile::remove(store::Database::defaultFilePath() + QLatin1String(suffix));
        }
    }

    /// The app's QML files as a module on disk: the executable's own copy
    /// is compiled into it and cannot be linked here.
    void writeModule()
    {
        const QDir from(QStringLiteral(ALOHA_QML_DIR));
        const QString to = dir_.filePath(QStringLiteral("Aloha"));
        QVERIFY(QDir().mkpath(to + QStringLiteral("/sounds")));
        QByteArray qmldir = "module Aloha\n";
        const QStringList files = from.entryList({QStringLiteral("*.qml"), QStringLiteral("*.js")}, QDir::Files);
        for (const QString& file : files) {
            QVERIFY(QFile::copy(from.filePath(file), to + u'/' + file));
            if (file.endsWith(QLatin1String(".js"))) {
                continue;
            }
            const QByteArray name = file.chopped(4).toUtf8();
            qmldir += (name == "Theme" || name == "Sounds" ? "singleton " : "") + name + " 1.0 " + name + ".qml\n";
        }
        const QDir sounds(QStringLiteral(ALOHA_QML_DIR "/../sounds"));
        for (const QString& file : sounds.entryList(QDir::Files)) {
            QFile::copy(sounds.filePath(file), to + QStringLiteral("/sounds/") + file);
        }
        QFile out(to + QStringLiteral("/qmldir"));
        QVERIFY(out.open(QIODevice::WriteOnly));
        out.write(qmldir);
    }

    void seed(bool nextcloud)
    {
        store::Database db(store::Database::defaultFilePath());
        QVERIFY(db.open());
        store::AccountRepository accounts(db);
        store::StoredAccount a;
        a.instanceHost = QStringLiteral("cloud.example");
        a.apiBase = QUrl(QStringLiteral("https://cloud.example/"));
        a.handle = QStringLiteral("alice@cloud.example");
        a.displayName = QStringLiteral("Alice");
        a.serverAccountId = QStringLiteral("1");
        a.capabilities.apiBase = a.apiBase;
        a.capabilities.softwareName = QStringLiteral("nextcloud social");
        a.capabilities.collections = true;
        const QString id = accounts.upsert(a);
        const QString token = QStringLiteral("mock-access-token");
        credentials_->store(QString::fromLatin1(platform::CredentialStore::kTokenService), id, token);
        if (nextcloud) {
            const QJsonObject login{{QStringLiteral("server"), QStringLiteral("https://cloud.example/")},
                                    {QStringLiteral("loginName"), QStringLiteral("alice")},
                                    {QStringLiteral("appPassword"), QStringLiteral("app-password")}};
            credentials_->store(QStringLiteral("com.nextcloud.AlohaSocial.nextcloud"), id,
                                QString::fromUtf8(QJsonDocument(login).toJson(QJsonDocument::Compact)));
        }
        server_->setAccountForToken(token, QStringLiteral("1"), QStringLiteral("alice"));
        QSettings().setValue(QStringLiteral("session/lastAccountId"), id);
    }

    void start(bool nextcloud = true)
    {
        seed(nextcloud);
        bringUp();
        QTRY_VERIFY(app_->session->pages()->available());
    }

    /// The main window, for whoever is signed in by now or for nobody.
    void bringUp()
    {
        app_ = std::make_unique<App>();
        App& a = *app_;
        followTokens(&a.tokens, QQuickStyle::name());
        a.session = std::make_unique<SessionController>(&a.timeline, &a.thread, &a.composer, &a.notifications,
                                                        &a.tokens, server_.get());
        a.session->setExternalUrlOpener([this](const QUrl& url) { browser_.append(url); });
        a.desktop = std::make_unique<DesktopController>(a.session.get(), &a.notifications,
                                                        DesktopController::Services{});
        a.media = std::make_unique<MediaActions>(a.session->networkAccessManager());
        a.engine = std::make_unique<QQmlApplicationEngine>();
        QQmlApplicationEngine& engine = *a.engine;
        engine.addImportPath(dir_.path());
        engine.addImageProvider(QString::fromLatin1(media::BlurHashProvider::kId), new media::BlurHashProvider);
        engine.addImageProvider(QString::fromLatin1(IconProvider::kId), new IconProvider);
        engine.addImageProvider(QString::fromLatin1(RoundImageProvider::kId), new RoundImageProvider([] {
            thread_local MockServer pictures(MockServer::Flavour::NextcloudRewritten);
            return static_cast<QNetworkAccessManager*>(&pictures);
        }));
        QQmlContext* root = engine.rootContext();
        const QHash<QString, QObject*> names{
            {QStringLiteral("timelineModel"), &a.timeline}, {QStringLiteral("session"), a.session.get()},
            {QStringLiteral("threadModel"), &a.thread},     {QStringLiteral("composer"), &a.composer},
            {QStringLiteral("notificationModel"), &a.notifications},
            {QStringLiteral("mediaActions"), a.media.get()}, {QStringLiteral("chrome"), &a.chrome},
            {QStringLiteral("appMenu"), &a.menu},           {QStringLiteral("tokens"), &a.tokens},
            {QStringLiteral("settings"), a.session->settings()},
            {QStringLiteral("desktop"), a.desktop.get()},   {QStringLiteral("aboutApp"), &a.about},
            {QStringLiteral("updates"), &a.updates}};
        for (auto it = names.begin(); it != names.end(); ++it) {
            root->setContextProperty(it.key(), it.value());
        }
        engine.loadFromModule("Aloha", "Main");
        QVERIFY2(!engine.rootObjects().isEmpty(), "Main.qml did not load");
        window()->show();
        QVERIFY(QTest::qWaitForWindowExposed(window()));
    }

    [[nodiscard]] QQuickWindow* window() const
    {
        return qobject_cast<QQuickWindow*>(app_->engine->rootObjects().first());
    }
    [[nodiscard]] ServerPages* pages() const { return app_->session->pages(); }

    /// The visible window with this title.
    [[nodiscard]] static QQuickWindow* titled(const QString& title)
    {
        for (QWindow* w : QGuiApplication::allWindows()) {
            if (w->isVisible() && w->title() == title) {
                return qobject_cast<QQuickWindow*>(w);
            }
        }
        return nullptr;
    }
    QQuickWindow* open(const QString& page, const QString& title, const QVariantMap& about = {})
    {
        pages()->open(page, about);
        QQuickWindow* w = nullptr;
        [&] { QTRY_VERIFY2((w = titled(title)) != nullptr, qPrintable(page)); }();
        return w;
    }

    static void walk(QQuickItem* item, const std::function<bool(QQuickItem*)>& visit)
    {
        if (!item->isVisible() || !visit(item)) {
            return;
        }
        const QList<QQuickItem*> children = item->childItems();
        for (QQuickItem* child : children) {
            walk(child, visit);
        }
    }
    /// The visible item showing exactly this text; a control when asked for.
    static QQuickItem* find(QQuickWindow* window, const QString& text, bool control = false)
    {
        QQuickItem* found = nullptr;
        walk(window->contentItem(), [&](QQuickItem* item) {
            if (found == nullptr && item->property("text").toString() == text
                && (!control || item->metaObject()->indexOfSignal("clicked()") >= 0)) {
                found = item;
            }
            return found == nullptr;
        });
        return found;
    }
    static bool shows(QQuickWindow* window, const QString& part)
    {
        bool found = false;
        walk(window->contentItem(), [&](QQuickItem* item) {
            found = found || item->property("text").toString().contains(part);
            return !found;
        });
        return found;
    }
    static void press(QQuickWindow* window, const QString& text)
    {
        QQuickItem* item = nullptr;
        QTRY_VERIFY2((item = find(window, text, true)) != nullptr, qPrintable(text));
        QTRY_VERIFY2(item->isEnabled(), qPrintable(text));
        QVERIFY(QMetaObject::invokeMethod(item, "click"));
    }
    /// Text into the field that asks for `what`.
    static void type(QQuickWindow* window, const QString& what, const QString& text)
    {
        QQuickItem* field = nullptr;
        walk(window->contentItem(), [&](QQuickItem* item) {
            if (item->property("placeholderText").toString() == what) {
                field = item;
            }
            return field == nullptr;
        });
        QVERIFY2(field != nullptr, qPrintable(what));
        field->setProperty("text", text);
    }
    void picture(QQuickWindow* window, const QString& name)
    {
        const QString folder = qEnvironmentVariable("ALOHA_SHOTS");
        if (!folder.isEmpty()) {
            QTest::qWait(300);
            QVERIFY(window->grabWindow().save(folder + u'/' + name + QStringLiteral(".png")));
        }
    }
    [[nodiscard]] QJsonObject sent(const QByteArray& method, const QString& path) const
    {
        const auto all = server_->requestsTo(method, path);
        return all.isEmpty() ? QJsonObject() : QJsonDocument::fromJson(all.last().body).object();
    }
    QQuickWindow* settings(const QString& page)
    {
        return open(QStringLiteral("settings"), QStringLiteral("Settings"), {{QStringLiteral("page"), page}});
    }

public Q_SLOTS:
    void openInBrowser(const QUrl& url) { browser_.append(url); }

private:
    const testing::FixtureVerifier verifier_;
    QDateTime directoryNow_ = testing::directoryTime();

    /// The sign-in screen, up to the list of servers.
    void openDirectory(const char* keys, const char* servers)
    {
        for (const auto& [name, file] : {std::pair{"keys", keys}, std::pair{"servers", servers}}) {
            server_->answerNext("GET", QStringLiteral("/lists/v1/%1.json").arg(QLatin1String(name)), 200,
                                testing::directoryFile(QString::fromLatin1(file)), 10);
        }
        bringUp();
        app_->session->directory()->setTrust(testing::testTrust(&verifier_, &directoryNow_));
        app_->session->directory()->setFolder(dir_.filePath(QStringLiteral("directory")));
        QDir(dir_.filePath(QStringLiteral("directory"))).removeRecursively();
        press(window(), QStringLiteral("Don't have an account yet?"));
        press(window(), QStringLiteral("Find a server in the Aloha Directory"));
        QTRY_VERIFY(shows(window(), QStringLiteral("Servers in the Aloha Directory")));
        QTRY_VERIFY(!app_->session->directory()->loading());
    }
    [[nodiscard]] QString typedAddress()
    {
        QString text;
        walk(window()->contentItem(), [&](QQuickItem* item) {
            if (item->property("placeholderText").toString().startsWith(QLatin1String("cloud.example.com or"))) {
                text = item->property("text").toString();
            }
            return true;
        });
        return text;
    }

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(dir_.isValid());
        QStandardPaths::setTestModeEnabled(true);
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir_.path());
        QDesktopServices::setUrlHandler(QStringLiteral("https"), this, "openInBrowser");
        QDesktopServices::setUrlHandler(QStringLiteral("http"), this, "openInBrowser");
        qmlRegisterType<media::MpvPlayer>("Aloha.Media", 1, 0, "MpvPlayer");
        writeModule();
    }

    void init()
    {
        removeCache();
        QSettings().clear();
        QSettings().setValue(QStringLiteral("safety/pledged"), true);
        credentials_ = std::make_unique<platform::MemoryCredentialStore>();
        platform::CredentialStore::setOverride(credentials_.get());
        server_ = std::make_unique<MockServer>(MockServer::Flavour::NextcloudRewritten);
        browser_.clear();
        warnings_.clear();
        warnings = &warnings_;
        previous = qInstallMessageHandler(collect);
    }

    void cleanup()
    {
        if (app_) {
            app_->engine.reset();
        }
        app_.reset();
        server_.reset();
        platform::CredentialStore::setOverride(nullptr);
        credentials_.reset();
        removeCache();
        warnings = nullptr;
        qInstallMessageHandler(previous);
        QStringList seen = std::exchange(warnings_, {});
        // A profile's header is a picture on a server that isn't there.
        seen.removeIf([](const QString& line) { return line.contains(QLatin1String("QML QQuickImage")); });
        QVERIFY2(seen.isEmpty(), qPrintable(seen.join(u'\n')));
    }

    void bluesky()
    {
        start();
        QQuickWindow* w = open(QStringLiteral("bluesky"), QStringLiteral("Bluesky"));
        QTRY_VERIFY(shows(w, QStringLiteral("bsky")));
        picture(w, QStringLiteral("bluesky"));
    }

    void withoutTheNextcloudTheWayToItIsShown()
    {
        start(false);
        QQuickWindow* w = open(QStringLiteral("bluesky"), QStringLiteral("Bluesky"));
        QTRY_VERIFY(find(w, QStringLiteral("Connect your Nextcloud…"), true) != nullptr);
        QVERIFY(server_->requestsTo("GET", QStringLiteral("/api/v1/social/bluesky/identity")).isEmpty());
        picture(w, QStringLiteral("bluesky-unconnected"));
        press(w, QStringLiteral("Connect your Nextcloud…"));
        QTRY_VERIFY(titled(QStringLiteral("Settings")) != nullptr);
    }

    void statisticsNameWhatTheyCount()
    {
        start();
        QQuickWindow* w = open(QStringLiteral("statistics"), QStringLiteral("Statistics"));
        QTRY_VERIFY(find(w, QStringLiteral("Posts with no reply")) != nullptr);
        for (const char* part : {"Posts by month", "Who could see them", "#photography", "Longest streak",
                                 "The harbour at six in the morning", "@bob@other.example", "Servers delivered to"}) {
            QVERIFY2(shows(w, QString::fromLatin1(part)), part);
        }
        w->setHeight(2300);
        picture(w, QStringLiteral("statistics"));
        press(w, QStringLiteral("All time"));
        QTRY_VERIFY(server_->requestsTo("GET", QStringLiteral("/api/v1/statistics")).last()
                        .url.query().contains(QStringLiteral("days=0")));
    }

    void theYearIsReadCardByCard()
    {
        start();
        QQuickWindow* w = open(QStringLiteral("year"), QStringLiteral("Your year"));
        QTRY_VERIFY(find(w, QStringLiteral("2026")) != nullptr);
        QTRY_VERIFY(!server_->requestsTo("POST", QStringLiteral("/api/v1/annual_reports/2026/read")).isEmpty());
        const QStringList cards{QStringLiteral("posts written"), QStringLiteral("Month by month"),
                                QStringLiteral("What you wrote about"), QStringLiteral("The best one"),
                                QStringLiteral("That was 2026.")};
        for (const QString& card : cards) {
            press(w, QStringLiteral("Next"));
            QTRY_VERIFY2(shows(w, card), qPrintable(card));
            picture(w, QStringLiteral("year-%1").arg(cards.indexOf(card)));
        }
        QVERIFY(!find(w, QStringLiteral("Next"), true)->isEnabled());
    }

    void forYouSaysWhyAndTakesFewer()
    {
        server_->setSocial(QStringLiteral("reasons"), true);
        server_->setSocial(QStringLiteral("interests"), QJsonObject{{QStringLiteral("learning"), true}, {QStringLiteral("paused"), false},
                           {QStringLiteral("languages"), QJsonArray{QStringLiteral("de")}}, {QStringLiteral("noticeAcknowledged"), false},
                           {QStringLiteral("tags"), true}});
        start();
        app_->session->setSource(QStringLiteral("interests"));
        QTRY_VERIFY(shows(window(), QStringLiteral("Because you read about #photography")));
        QTRY_VERIFY(shows(window(), QStringLiteral("About For you")));
        picture(window(), QStringLiteral("for-you"));
        press(window(), QStringLiteral("Got it"));
        QTRY_VERIFY(!shows(window(), QStringLiteral("About For you")));
        pages()->forYou()->showFewer(QStringLiteral("302"));
        QTRY_VERIFY(shows(window(), QStringLiteral("You'll see fewer posts like that.")));
        // Asked of the list: it keeps a removed row, unseen, to use again.
        QTRY_COMPARE(app_->timeline.indexOfStatus(QStringLiteral("302")), -1);
        picture(window(), QStringLiteral("for-you-undo"));
        press(window(), QStringLiteral("Undo"));
        QTRY_COMPARE(app_->timeline.indexOfStatus(QStringLiteral("302")), 1);

        QQuickWindow* w = open(QStringLiteral("interests"), QStringLiteral("For you"));
        QTRY_VERIFY(find(w, QStringLiteral("#nextcloud"), true) != nullptr);
        picture(w, QStringLiteral("interests"));
        press(w, QStringLiteral("Remove"));
        QTRY_COMPARE(sent("PUT", QStringLiteral("/api/v1/interests/settings")),
                     (QJsonObject{{QStringLiteral("languages"), QJsonArray{}}}));
        press(w, QStringLiteral("Learn from my reading"));
        QTRY_VERIFY(pages()->forYou()->learningOff());
        QTRY_VERIFY(shows(window(), QStringLiteral("Learning is off")));
    }

    void whereAPostWent()
    {
        start();
        QQuickWindow* w = open(QStringLiteral("delivery"), QStringLiteral("Delivery"),
                               {{QStringLiteral("status"), QStringLiteral("5")}});
        QTRY_VERIFY(shows(w, QStringLiteral("slow.example")));
        QVERIFY(shows(w, QStringLiteral("Failing")));
        picture(w, QStringLiteral("delivery"));
    }

    void theWeekIsSaidInWordsWhenAskedFor()
    {
        server_->setSocial(QStringLiteral("recap"), QJsonObject{{QStringLiteral("enabled"), true},
                           {QStringLiteral("this_week"), 4}, {QStringLiteral("last_week"), 7}});
        start();
        QTRY_VERIFY(shows(window(), QStringLiteral("4 post(s) this week. Down from 7 post(s) last week.")));
        picture(window(), QStringLiteral("looking-back"));
    }

    void onThisDayAndTheWeek()
    {
        start();
        press(window(), QStringLiteral("Look back"));
        QQuickWindow* w = nullptr;
        QTRY_VERIFY((w = titled(QStringLiteral("On this day"))) != nullptr);
        QTRY_VERIFY(shows(w, QStringLiteral("1 year(s) ago")) || shows(w, QStringLiteral("1 year ago")));
        QVERIFY(!shows(window(), QStringLiteral("this week.")));
        press(w, QStringLiteral("Weekly recap"));
        QTRY_COMPARE(sent("POST", QStringLiteral("/api/v1/memories/recap")),
                     (QJsonObject{{QStringLiteral("enabled"), true}}));
        QTRY_VERIFY(shows(w, QStringLiteral("this week.")));
        QTRY_VERIFY(shows(window(), QStringLiteral("this week.")));
        picture(w, QStringLiteral("memories"));
    }

    void peopleAreNamedInAPicture()
    {
        start();
        QTRY_VERIFY(app_->timeline.rowCount() > 0);
        const QString id = app_->timeline.statusIdAt(0);
        QQuickWindow* w = open(QStringLiteral("tag-people"), QStringLiteral("Tag people"), {{QStringLiteral("status"), id}});
        type(w, QStringLiteral("alice@cloud.example, bob"), QStringLiteral("@carol@other.example, nobody@x"));
        press(w, QStringLiteral("Save"));
        QTRY_VERIFY(shows(w, QStringLiteral("couldn't find nobody@x")));
        picture(w, QStringLiteral("tag-people"));
        QTRY_VERIFY(shows(window(), QStringLiteral("With carol")));
        type(w, QStringLiteral("alice@cloud.example, bob"), QString());
        press(w, QStringLiteral("Save"));
        QTRY_VERIFY(!w->isVisible());
        QTRY_VERIFY(!shows(window(), QStringLiteral("With carol")));
    }

    void aPlaceOpensThePostsMadeThere()
    {
        start();
        pages()->openPlace({{QStringLiteral("id"), QStringLiteral("12")}, {QStringLiteral("name"), QStringLiteral("Lisbon")},
                            {QStringLiteral("country"), QStringLiteral("Portugal")}});
        QTRY_VERIFY(shows(window(), QStringLiteral("From the harbour 703")));
        QVERIFY(shows(window(), QStringLiteral("Public posts made here.")));
        // The title, and the place under each post.
        QTRY_VERIFY(shows(window(), QStringLiteral("Lisbon, Portugal")));
        picture(window(), QStringLiteral("place"));
    }

    void aReplyIsPutAwayAndShownAgain()
    {
        server_->setSocial(QStringLiteral("put_away"), 802);
        start();
        QTRY_VERIFY(app_->timeline.rowCount() > 0);
        app_->session->openThread(app_->timeline.statusIdAt(0));
        QTRY_VERIFY(shows(window(), QStringLiteral("Reply hidden by the author")));
        QVERIFY(shows(window(), QStringLiteral("Reply 801")));
        QVERIFY(!shows(window(), QStringLiteral("Reply 802")));
        picture(window(), QStringLiteral("hidden-reply"));
        press(window(), QStringLiteral("Unhide"));
        QTRY_VERIFY(shows(window(), QStringLiteral("Reply 802")));
        QTRY_VERIFY(!server_->requestsTo("POST", QStringLiteral("/api/v1/statuses/802/unhide_reply")).isEmpty());
        pages()->setReplyHidden(QStringLiteral("801"), true);
        QTRY_VERIFY(!shows(window(), QStringLiteral("Reply 801")));
    }

    /// The item of an open menu, by its words.
    static QObject* menuItem(QObject* menu, const QString& text)
    {
        for (int i = 0; i < menu->property("count").toInt(); ++i) {
            QQuickItem* item = nullptr;
            QMetaObject::invokeMethod(menu, "itemAt", Q_RETURN_ARG(QQuickItem*, item), Q_ARG(int, i));
            if (item != nullptr && item->property("text").toString() == text) {
                return item;
            }
        }
        return nullptr;
    }

    void whoMayReplyAndQuoteIsInTheMenuOfOnesOwnPost()
    {
        start();
        QTRY_VERIFY(app_->timeline.rowCount() > 0);
        QQmlComponent component(app_->engine.get());
        component.setData("import QtQuick\nimport Aloha\n"
                          "PostMenu { app: session; media: mediaActions; statusId: \"5\"; accountId: \"1\"; authorName: \"Alice\";"
                          " statusUrl: \"\"; language: \"\"; translated: false; edited: false; muted: false; pinned: false;"
                          " own: true; links: []; hasMedia: true; shareAnchor: Item {}"
                          " social: ({ reply_policy: \"followers\", quote_approval: { automatic: [], manual: [] } }) }", QUrl());
        std::unique_ptr<QObject> menu(component.create(app_->engine->rootContext()));
        QVERIFY2(menu != nullptr, qPrintable(component.errorString()));
        for (const char* text : {"Tag people…", "Who can reply", "Who may quote this", "Archive"}) {
            QVERIFY2(menuItem(menu.get(), QString::fromUtf8(text)) != nullptr, text);
        }
        QVERIFY(menuItem(menu.get(), QStringLiteral("Show fewer like this")) == nullptr);
        QVERIFY(menuItem(menu.get(), QStringLiteral("Hide reply")) == nullptr);
        QObject* quotes = menuItem(menu.get(), QStringLiteral("Who may quote this"))->property("subMenu").value<QObject*>();
        QVERIFY(quotes != nullptr);
        QCOMPARE(menuItem(quotes, QStringLiteral("Nobody but me"))->property("checked").toBool(), true);
        QObject* replies = menuItem(menu.get(), QStringLiteral("Who can reply"))->property("subMenu").value<QObject*>();
        QCOMPARE(menuItem(replies, QStringLiteral("Your followers"))->property("checked").toBool(), true);
        QVERIFY(QMetaObject::invokeMethod(menuItem(quotes, QStringLiteral("Anybody")), "triggered"));
        QTRY_COMPARE(sent("PUT", QStringLiteral("/api/v1/statuses/5/interaction_policy")),
                     (QJsonObject{{QStringLiteral("quote_approval_policy"), QStringLiteral("public")}}));
    }

    void whoIsAlwaysLetThrough()
    {
        start();
        QQuickWindow* w = settings(QStringLiteral("safety"));
        QTRY_VERIFY(shows(w, QStringLiteral("@erin@other.example")));
        w->setHeight(1300);
        picture(w, QStringLiteral("settings-allowed"));
        press(w, QStringLiteral("Filter again"));
        QTRY_VERIFY(!shows(w, QStringLiteral("@erin@other.example")));
        QVERIFY(shows(w, QStringLiteral("@dana")));
    }

    void discoverHasStarterPacksAndPictures()
    {
        start();
        Q_EMIT app_->session->modeRequested(10);
        QTRY_VERIFY(shows(window(), QStringLiteral("Suggested for you")));
        press(window(), QStringLiteral("Starter packs"));
        QTRY_VERIFY(shows(window(), QStringLiteral("Nextcloud people")));
        picture(window(), QStringLiteral("discover"));
        press(window(), QStringLiteral("Photographers"));
        QQuickWindow* w = nullptr;
        QTRY_VERIFY((w = titled(QStringLiteral("Photographers"))) != nullptr);
        QTRY_VERIFY(shows(w, QStringLiteral("@frida@other.example")));
        QVERIFY(shows(w, QStringLiteral("late@slow.example")));
        press(w, QStringLiteral("Follow everyone"));
        QTRY_VERIFY(shows(w, QStringLiteral("Now following 2")));
        picture(w, QStringLiteral("starter-pack"));
        press(w, QStringLiteral("All starter packs"));
        QTRY_VERIFY(titled(QStringLiteral("Starter packs")) == w);
        QTRY_VERIFY(shows(w, QStringLiteral("Nextcloud people")));

        // The web app's tabs in its order, then the two only this app has.
        double before = 0;
        for (const char* name : {"People", "Starter packs", "Photos", "Videos", "Hashtags", "Posts", "Links"}) {
            const QQuickItem* tab = find(window(), QString::fromUtf8(name), true);
            QVERIFY2(tab != nullptr, name);
            QVERIFY2(tab->mapToScene({}).x() > before, name);
            before = tab->mapToScene({}).x();
        }

        press(window(), QStringLiteral("Videos"));   // the tab, not the feed beside it
        // Two pages of a grid that the first did not fill, and the empty one that ends it.
        QTRY_COMPARE(server_->requestsTo("GET", QStringLiteral("/api/v2/discover/posts")).size(), 3);
        picture(window(), QStringLiteral("discover-videos"));
    }

    /// The web and Apple apps' names first, then what only this app has.
    void theAccountMenuIsInOrder()
    {
        start();
        QQuickItem* sidebar = nullptr;
        walk(window()->contentItem(), [&](QQuickItem* item) {
            if (item->metaObject()->indexOfMethod("openAccountMenu()") >= 0) {
                sidebar = item;
            }
            return sidebar == nullptr;
        });
        QVERIFY(sidebar != nullptr);
        QVERIFY(QMetaObject::invokeMethod(sidebar, "openAccountMenu"));
        QTRY_VERIFY(shows(window(), QStringLiteral("My profile")));
        QTest::qWait(200);
        picture(window(), QStringLiteral("account-menu"));
        double above = 0;
        for (const char* name : {"My profile", "Follow requests", "Your lists", "Collections", "Statistics", "Your year",
                                 "Bluesky", "Focus", "Settings…", "Add account…", "Sign out…"}) {
            const QQuickItem* entry = find(window(), QString::fromUtf8(name), true);
            QVERIFY2(entry != nullptr, name);
            const double y = entry->mapToScene({}).y();
            QVERIFY2(y > above, name);
            above = y;
        }
    }

    void hashtagsAreFeaturedOnOnesOwnProfile()
    {
        start();
        app_->session->openProfile(QStringLiteral("1"));
        press(window(), QStringLiteral("Feature hashtags…"));
        QQuickWindow* w = nullptr;
        QTRY_VERIFY((w = titled(QStringLiteral("Featured hashtags"))) != nullptr);
        QTRY_VERIFY(shows(w, QStringLiteral("Featured hashtags appear")));
        type(w, QStringLiteral("hashtag"), QStringLiteral("not a tag"));
        QTRY_VERIFY(shows(w, QStringLiteral("That isn't a hashtag.")));
        type(w, QStringLiteral("hashtag"), QStringLiteral("#Straße"));
        press(w, QStringLiteral("Feature this hashtag"));
        QTRY_VERIFY(shows(w, QStringLiteral("#straße")));
        press(w, QStringLiteral("#cycling"));
        QTRY_VERIFY(find(w, QStringLiteral("#cycling"), true) == nullptr);   // no longer offered
        // The profile behind the window follows.
        QTRY_COMPARE(app_->session->profile()->featuredTags().size(), 2);
        picture(w, QStringLiteral("featured-tags"));
        picture(window(), QStringLiteral("own-profile"));
        press(w, QStringLiteral("Remove"));
        QTRY_COMPARE(app_->session->profile()->featuredTags().size(), 1);
    }

    void collectionsOnSomebodysProfile()
    {
        start();
        app_->session->openProfile(QStringLiteral("7"));
        QTRY_VERIFY(shows(window(), QStringLiteral("Bridges")));
        picture(window(), QStringLiteral("profile-collections"));
        press(window(), QStringLiteral("Harbours"));
        QTRY_VERIFY(shows(window(), QStringLiteral("Harbour 0")));
        QVERIFY(shows(window(), QStringLiteral("Boats and light")));
        app_->session->saved()->loadOlder();
        QTRY_VERIFY(std::ranges::any_of(server_->requestsTo("GET", QStringLiteral("/api/v1/collections/31/items")),
                                        [](const auto& r) { return r.url.toString().contains(QLatin1String("offset=40")); }));
    }

    void aVideosChaptersAndHowToSupportItsMaker()
    {
        start();
        Q_EMIT app_->session->modeRequested(3);
        // As Continue watching opens it: without a description.
        window()->setProperty("watching", QVariantMap{{QStringLiteral("statusId"), QStringLiteral("13")}, {QStringLiteral("url"), QString()},
                                                      {QStringLiteral("title"), QStringLiteral("video 13")}, {QStringLiteral("author"), QStringLiteral("Alice")},
                                                      {QStringLiteral("accountId"), QStringLiteral("1")}, {QStringLiteral("preview"), QString()}});
        QTRY_VERIFY(shows(window(), QStringLiteral("Building a boat")));
        QVERIFY(shows(window(), QStringLiteral("How-To · German · Attribution")));
        QVERIFY(shows(window(), QStringLiteral("Support the author")));
        QVERIFY(shows(window(), QStringLiteral("Status number 13")));
        press(window(), QStringLiteral("The keel"));
        picture(window(), QStringLiteral("watch"));
    }

    void importsAreWatchedUntilTheyAreDone()
    {
        const auto job = [](int id, const char* kind, const char* status, const QJsonObject& report) {
            return QJsonObject{{QStringLiteral("id"), id}, {QStringLiteral("kind"), QLatin1String(kind)}, {QStringLiteral("status"), QLatin1String(status)},
                               {QStringLiteral("total"), 4}, {QStringLiteral("done"), 3}, {QStringLiteral("skipped"), 0}, {QStringLiteral("failed"), 1},
                               {QStringLiteral("report"), report}};
        };
        server_->setSocial(QStringLiteral("imports"),
                           QJsonArray{job(9, "follows", "running", {}),
                                      job(8, "posts", "failed", {{QStringLiteral("code"), QStringLiteral("export-instagram-html")}, {QStringLiteral("error"), QStringLiteral("this is the HTML download")}})});
        start();
        QQuickWindow* w = open(QStringLiteral("moving"), QStringLiteral("Moving your account"));
        QTRY_VERIFY(shows(w, QStringLiteral("Instagram made this as web pages")));
        QVERIFY(shows(w, QStringLiteral("Running")));
        picture(w, QStringLiteral("moving"));
        QTRY_VERIFY(shows(w, QStringLiteral("gone@old.example: not found")));   // asked again by itself
        press(w, QStringLiteral("Clear"));
        QTRY_VERIFY(!shows(w, QStringLiteral("gone@old.example: not found")));
        type(w, QStringLiteral("Address of a video elsewhere"), QStringLiteral("https://tube.example/w/1"));
        press(w, QStringLiteral("Bring it here"));
        QTRY_VERIFY(shows(w, QStringLiteral("The video is among your posts now.")));
    }

    void movingHereAndAwayAgain()
    {
        start();
        QQuickWindow* w = open(QStringLiteral("moving"), QStringLiteral("Moving your account"));
        type(w, QStringLiteral("old@server.example"), QStringLiteral("alice@old.example"));
        press(w, QStringLiteral("Look it up"));
        QTRY_VERIFY(shows(w, QStringLiteral("Alice of old")));
        QVERIFY(shows(w, QStringLiteral("Follow who it follows (12) · hidden there; use its export file")));
        picture(w, QStringLiteral("moving-here"));
        press(w, QStringLiteral("Move here from @alice@old.example"));
        press(w, QStringLiteral("Tell @alice@old.example to move its followers…"));
        QTRY_VERIFY(shows(w, QStringLiteral("Waiting for @alice@old.example to confirm the move.")));
        QCOMPARE(browser_.last().host(), QStringLiteral("old.example"));
        QTRY_VERIFY(shows(w, QStringLiteral("@alice@old.example has moved its followers here.")));

        // Away: not before the own handle is typed, a question, the password.
        QTRY_VERIFY(shows(w, QStringLiteral("Move away…")));
        QVERIFY(!find(w, QStringLiteral("Move away…"), true)->isEnabled());
        type(w, QStringLiteral("new@server.example"), QStringLiteral("alice@noalias.example"));
        type(w, QStringLiteral("Type alice@cloud.example to confirm"), QStringLiteral("@alice"));
        QVERIFY(!find(w, QStringLiteral("Move away…"), true)->isEnabled());
        type(w, QStringLiteral("Type alice@cloud.example to confirm"), QStringLiteral("@alice@cloud.example"));
        press(w, QStringLiteral("Move away…"));
        press(w, QStringLiteral("Move my followers"));
        QTRY_VERIFY(find(w, QStringLiteral("Confirm"), true) != nullptr);
        QVERIFY(server_->requestsTo("POST", QStringLiteral("/api/v1/migration/move")).isEmpty());
        type(w, QStringLiteral("Nextcloud password"), QStringLiteral("nextcloud-password"));
        press(w, QStringLiteral("Confirm"));
        QTRY_VERIFY(shows(w, QStringLiteral("The new account doesn't name this one yet.")));
        picture(w, QStringLiteral("moving-away"));
        press(w, QStringLiteral("Cancel"));
        type(w, QStringLiteral("new@server.example"), QStringLiteral("alice@new.example"));
        press(w, QStringLiteral("Move away…"));
        press(w, QStringLiteral("Move my followers"));
        QTRY_VERIFY(find(w, QStringLiteral("Confirm"), true) != nullptr);
        type(w, QStringLiteral("Nextcloud password"), QStringLiteral("nextcloud-password"));
        press(w, QStringLiteral("Confirm"));
        QTRY_VERIFY(shows(w, QStringLiteral("This account has moved to https://new.example/@alice.")));
    }

    void signingOutClosesThePagesOfTheAccount()
    {
        start();
        QQuickWindow* w = open(QStringLiteral("starter-packs"), QStringLiteral("Starter packs"));
        QTRY_VERIFY(w->isVisible());
        app_->session->removeAccount({});
        QTRY_VERIFY(!w->isVisible());
        QVERIFY(!pages()->available());
    }

    void theAccountIsDeletedAndSignedOutOf()
    {
        start();
        const QString id = QSettings().value(QStringLiteral("session/lastAccountId")).toString();
        QVERIFY(credentials_->retrieve(QString::fromLatin1(platform::CredentialStore::kTokenService), id).has_value());
        QQuickWindow* w = open(QStringLiteral("delete-account"), QStringLiteral("Delete account"));
        QTRY_VERIFY(find(w, QStringLiteral("Delete this Social account…"), true) != nullptr);
        QVERIFY(!find(w, QStringLiteral("Delete this Social account…"), true)->isEnabled());
        type(w, QStringLiteral("alice@cloud.example"), QStringLiteral("alice@cloud.example"));
        picture(w, QStringLiteral("delete-account"));
        press(w, QStringLiteral("Delete this Social account…"));
        QTRY_VERIFY(find(w, QStringLiteral("Delete for good"), true) != nullptr);
        QVERIFY(server_->requestsTo("POST", QStringLiteral("/api/v1/account/delete")).isEmpty());
        press(w, QStringLiteral("Delete for good"));
        QTRY_VERIFY(!app_->session->signedIn());
        QTRY_VERIFY(!w->isVisible());
        QVERIFY(!credentials_->retrieve(QString::fromLatin1(platform::CredentialStore::kTokenService), id).has_value());
    }

    void theSwitchesOnTheServer()
    {
        start();
        QQuickWindow* w = settings(QStringLiteral("nextcloud"));
        press(w, QStringLiteral("Hide posts made with AI"));
        QTRY_COMPARE(sent("PATCH", QStringLiteral("/api/v1/social/ai_content")),
                     (QJsonObject{{QStringLiteral("hide"), true}}));
        QTRY_VERIFY(find(w, QStringLiteral("Hide posts made with AI"), true)->property("checked").toBool());
        QTRY_VERIFY(shows(w, QStringLiteral("As they arrive")));
        picture(w, QStringLiteral("settings-nextcloud"));
        press(w, QStringLiteral("In a digest"));
        QTRY_COMPARE(sent("PATCH", QStringLiteral("/api/v1/social/notification_delivery")),
                     (QJsonObject{{QStringLiteral("mode"), QStringLiteral("digest")}}));
        press(w, QStringLiteral("Add digest time"));
        QTRY_VERIFY(sent("PATCH", QStringLiteral("/api/v1/social/notification_delivery"))
                        .value(u"times").toArray().size() == 3);
        press(w, QStringLiteral("Quiet hours"));
        QTRY_COMPARE(sent("PATCH", QStringLiteral("/api/v1/social/notification_delivery")).value(u"quiet").toObject(),
                     (QJsonObject{{QStringLiteral("from"), QStringLiteral("22:00")},
                                  {QStringLiteral("to"), QStringLiteral("07:00")}}));
        picture(w, QStringLiteral("settings-delivery"));
    }

    void anAppIsSignedOutAfterAsking()
    {
        start();
        QQuickWindow* w = settings(QStringLiteral("nextcloud"));
        press(w, QStringLiteral("Revoke access"));
        QVERIFY(server_->requestsTo("DELETE", QStringLiteral("/api/v1/authorized_apps/9")).isEmpty());
        QTRY_VERIFY(shows(w, QStringLiteral("will lose access")));
        picture(w, QStringLiteral("settings-revoke"));
        // The dialog's own button, not the row's behind it.
        QQuickItem* overlay = nullptr;
        walk(w->contentItem(), [&](QQuickItem* item) {
            if (item->property("text").toString() == QLatin1String("Revoke access")
                && item->metaObject()->indexOfSignal("clicked()") >= 0) {
                overlay = item;
            }
            return true;
        });
        QVERIFY(QMetaObject::invokeMethod(overlay, "click"));
        QTRY_COMPARE(server_->social(QStringLiteral("apps")).toArray().size(), 1);
        QTRY_VERIFY(!shows(w, QStringLiteral("Tusky")));
    }

    void aChannelNeedsAHandle()
    {
        start();
        QQuickWindow* w = settings(QStringLiteral("nextcloud"));
        QTRY_VERIFY(shows(w, QStringLiteral("@alice_channel")));
        press(w, QStringLiteral("New channel…"));
        QTRY_VERIFY(find(w, QStringLiteral("Create"), true) != nullptr);
        QVERIFY(!find(w, QStringLiteral("Create"), true)->isEnabled());
        type(w, QStringLiteral("Handle"), QStringLiteral("cooking"));
        type(w, QStringLiteral("Name"), QStringLiteral("Cooking with Alice"));
        press(w, QStringLiteral("Create"));
        QTRY_VERIFY(shows(w, QStringLiteral("@cooking")));
        QCOMPARE(sent("POST", QStringLiteral("/api/v1/channels")).value(u"name").toString(),
                 QStringLiteral("Cooking with Alice"));
        picture(w, QStringLiteral("settings-channels"));
    }

    void aServerIsFoundInTheDirectoryAndJoined()
    {
        openDirectory("keys.json", "servers.json");
        QTRY_VERIFY(shows(window(), QStringLiteral("Hallo Hamburg")));
        for (const char* text : {"Suggested", "hallo.example.org", "A friendly test server called Hallo Hamburg.",
                                 "Sign-up with approval · Plenty of places", "Works with Bluesky", "No Bluesky"}) {
            QVERIFY2(shows(window(), QString::fromUtf8(text)), text);
        }
        picture(window(), QStringLiteral("directory"));

        // The keyboard alone: down to the second one, open it, and back.
        QTest::keyClick(window(), Qt::Key_Down);
        QTest::keyClick(window(), Qt::Key_Return);
        QTRY_VERIFY(shows(window(), QStringLiteral("Run by: Example e.V.")));
        QVERIFY(shows(window(), QStringLiteral("atelier.example.com")));
        picture(window(), QStringLiteral("directory-server"));
        press(window(), QStringLiteral("Privacy policy"));
        QTRY_COMPARE(browser_.last(), QUrl(QStringLiteral("https://atelier.example.com/privacy")));
        press(window(), QStringLiteral("Back to the list"));

        // Full since the list was made: said, and another one is suggested.
        server_->answerNext("GET", QStringLiteral("/api/v2/instance"), 200, R"({"registrations":{"enabled":false}})");
        press(window(), QStringLiteral("Hallo Hamburg"));
        press(window(), QStringLiteral("Choose this server"));
        QTRY_VERIFY(shows(window(), QStringLiteral("Hallo Hamburg is full by now.")));
        picture(window(), QStringLiteral("directory-full"));

        const QString page = QStringLiteral("https://atelier.example.com/signup");
        server_->answerNext("GET", QStringLiteral("/api/v2/instance"), 200,
                            R"({"registrations":{"enabled":true,"url":")" + page.toUtf8() + R"("}})");
        press(window(), QStringLiteral("Atelier"));
        press(window(), QStringLiteral("Choose this server"));
        QTRY_VERIFY(find(window(), QStringLiteral("I already have an account"), true) != nullptr);
        picture(window(), QStringLiteral("directory-confirmed"));
        press(window(), QStringLiteral("Create an account"));
        QCOMPARE(browser_.last(), QUrl(page));
        // Back here afterwards, Continue is all that is left to do.
        QTRY_VERIFY(!shows(window(), QStringLiteral("Servers in the Aloha Directory")));
        QCOMPARE(typedAddress(), QStringLiteral("atelier.example.com"));
        QVERIFY(!app_->session->signInFlow()->working());
    }

    void anAccountOnAListedServerGoesOnToSigningIn()
    {
        openDirectory("keys.json", "servers.json");
        server_->answerNext("GET", QStringLiteral("/api/v2/instance"), 200, R"({"registrations":{"enabled":true}})");
        press(window(), QStringLiteral("Works with Bluesky"));
        QTRY_VERIFY(!shows(window(), QStringLiteral("The Reef")));
        press(window(), QStringLiteral("Hallo Hamburg"));
        press(window(), QStringLiteral("Choose this server"));
        QTRY_VERIFY(find(window(), QStringLiteral("I already have an account"), true) != nullptr);
        QVERIFY(find(window(), QStringLiteral("Create an account"), true) == nullptr);
        press(window(), QStringLiteral("I already have an account"));
        QCOMPARE(typedAddress(), QStringLiteral("hallo.example.org"));
        QTRY_VERIFY(app_->session->signInFlow()->working()
                    || app_->session->signInFlow()->phase() == SignInController::Phase::Failed);
        QTRY_COMPARE(app_->session->signInFlow()->phase(), SignInController::Phase::Failed);
    }

    void aServerIsJoinedByKeyboardInLargeText()
    {
        const QString scale = QStringLiteral("appearance/textScale");
        QSettings().setValue(scale, 1.6);
        const auto back = qScopeGuard([&scale] { QSettings().remove(scale); });
        openDirectory("keys.json", "servers.json");
        window()->resize(760, 520);
        QTRY_VERIFY(shows(window(), QStringLiteral("Hallo Hamburg")));
        picture(window(), QStringLiteral("directory-large"));
        QTest::keyClick(window(), Qt::Key_Return);
        QQuickItem* choose = nullptr;
        QTRY_VERIFY((choose = find(window(), QStringLiteral("Choose this server"), true)) != nullptr);
        for (int i = 0; i < 6 && !choose->hasActiveFocus(); ++i) {
            QTest::keyClick(window(), Qt::Key_Tab);
        }
        QVERIFY(choose->hasActiveFocus());
        const auto inView = [](const QQuickItem* item) {
            const QRectF at = item->mapRectToScene(item->boundingRect());
            const QQuickItem* page = item->parentItem()->parentItem()->parentItem();   // the Flickable
            return page->mapRectToScene(page->boundingRect()).adjusted(0, -1, 0, 1).contains(at);
        };
        QTRY_VERIFY(inView(choose));

        const QString page = QStringLiteral("https://hallo.example.org/signup");
        server_->answerNext("GET", QStringLiteral("/api/v2/instance"), 200,
                            R"({"registrations":{"enabled":true,"url":")" + page.toUtf8() + R"("}})");
        QTest::keyClick(window(), Qt::Key_Space);
        QQuickItem* create = nullptr;
        QTRY_VERIFY((create = find(window(), QStringLiteral("Create an account"), true)) != nullptr);
        QTRY_VERIFY(create->hasActiveFocus());
        QTRY_VERIFY(inView(create));
        picture(window(), QStringLiteral("directory-large-server"));
        QTest::keyClick(window(), Qt::Key_Space);
        QTRY_COMPARE(browser_, QList<QUrl>{QUrl(page)});
    }

    void aDirectoryWithoutServersLooksIntended()
    {
        directoryNow_ = QDateTime::fromString(QStringLiteral("2026-12-31T12:00:00Z"), Qt::ISODate);
        const auto back = qScopeGuard([this] { directoryNow_ = testing::directoryTime(); });
        openDirectory("live-keys.json", "live-servers.json");
        // The live list, so the app's own root key.
        ServerDirectory::Trust trust = ServerDirectory::builtInTrust();
        trust.verifier = &verifier_;
        trust.clock = [this] { return directoryNow_; };
        app_->session->directory()->setTrust(trust);
        app_->session->directory()->reload();
        QTRY_VERIFY(shows(window(), QStringLiteral("No servers are listed yet.")));
        QVERIFY(find(window(), QStringLiteral("Try again"), true) == nullptr);
        picture(window(), QStringLiteral("directory-empty"));
        press(window(), QStringLiteral("Open the directory's website"));
        QCOMPARE(browser_.last(), QUrl(QStringLiteral("https://directory.aloha.social/")));
        press(window(), QStringLiteral("Type an address"));
        QTRY_VERIFY(!shows(window(), QStringLiteral("Servers in the Aloha Directory")));
    }

    void aListThatIsNotGenuineIsNotShown()
    {
        openDirectory("keys.json", "servers-tampered.json");
        QTRY_VERIFY(shows(window(), QStringLiteral("its signature could not be confirmed")));
        QVERIFY(!shows(window(), QStringLiteral("Hallo")));
        QVERIFY(find(window(), QStringLiteral("Type an address"), true) != nullptr);
        picture(window(), QStringLiteral("directory-refused"));
        press(window(), QStringLiteral("Try again"));
        QTRY_VERIFY(!app_->session->directory()->loading());
    }

    void withoutAVerifierTheWebsiteOpens()
    {
        bringUp();
        ServerDirectory::Trust none = ServerDirectory::builtInTrust();
        none.verifier = nullptr;
        app_->session->directory()->setTrust(none);
        press(window(), QStringLiteral("Don't have an account yet?"));
        press(window(), QStringLiteral("Find a server in the Aloha Directory"));
        QTRY_COMPARE(browser_, QList<QUrl>{QUrl(QStringLiteral("https://directory.aloha.social/"))});
        QVERIFY(server_->requests().isEmpty());
    }

    void aHeldPostSaysWhyAndCanBeWithdrawn()
    {
        start();
        Q_EMIT app_->menu.triggered(QStringLiteral("file.drafts"));
        press(window(), QStringLiteral("Waiting for review"));
        QTRY_VERIFY(shows(window(), QStringLiteral("My first <b>post</b>")));
        QTRY_VERIFY(shows(window(), QStringLiteral("This is the first post")));
        picture(window(), QStringLiteral("held"));
    }
};

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("AlohaTests"));
    // A folder of its own: two runs at once would empty each other's cache.
    QCoreApplication::setApplicationName(QStringLiteral("tst_AlohaPages-%1").arg(QCoreApplication::applicationPid()));
    QQuickStyle::setStyle(QStringLiteral("AlohaStyle"));
    TestPages test;
    const int failed = QTest::qExec(&test, argc, argv);
    for (const auto place : {QStandardPaths::AppDataLocation, QStandardPaths::CacheLocation}) {
        const QString dir = QStandardPaths::writableLocation(place);
        if (dir.contains(QCoreApplication::applicationName())) {
            QDir(dir).removeRecursively();
        }
    }
    return failed;
}

#include "tst_Pages.moc"

// SPDX-License-Identifier: GPL-3.0-or-later
// 05 — the main window as a person meets it: every size, both ways to the
// menu, the keyboard, a screen reader, and what other people write in it.
#include "WindowFixture.h"

#if QT_VERSION < QT_VERSION_CHECK(6, 10, 0)
#include <private/qguiapplication_p.h>
#include <qpa/qplatformaccessibility.h>
#include <qpa/qplatformintegration.h>
#endif

using namespace aloha;
using aloha::testing::FakePlayer;
using aloha::testing::QmlModules;
using aloha::testing::WindowApp;

class WindowTest : public QObject {
    Q_OBJECT

public:
    WindowTest(const QmlModules& modules, platform::LookChoice look)
        : modules_(modules), look_(std::move(look)) {}

private:
    const QmlModules& modules_;
    platform::LookChoice look_;
    std::unique_ptr<WindowApp> app_;

    void start(WindowApp::Options options = {},
               std::function<void(network::testing::MockServer&)> prepare = {})
    {
        app_.reset();
        app_ = std::make_unique<WindowApp>(modules_, look_, options, std::move(prepare));
        QVERIFY(app_->window != nullptr);
        QVERIFY(QTest::qWaitForWindowExposed(app_->window));
        if (options.signedIn) {
            QTRY_VERIFY(app_->timeline.rowCount() > 0);
            QTest::qWait(50);
        }
    }

    /// The timeline as `statuses`, whatever the server sent.
    void show(const QList<models::Status>& statuses)
    {
        app_->timeline.setStatuses(statuses);
        QTest::qWait(50);
    }

    static models::Status post(const QString& id)
    {
        models::Status s;
        s.id = id;
        s.uri = QStringLiteral("https://cloud.example/s/") + id;
        s.url = QUrl(QStringLiteral("https://cloud.example/@bob/") + id);
        s.createdAt = QDateTime::currentDateTimeUtc().addSecs(-600);
        s.content = QStringLiteral("<p>Post %1</p>").arg(id);
        s.account.id = QStringLiteral("2");
        s.account.username = QStringLiteral("bob");
        s.account.acct = QStringLiteral("bob@remote.example");
        s.account.displayName = QStringLiteral("Bob");
        s.visibilityRaw = QStringLiteral("public");
        return s;
    }

private slots:
    void cleanup() { app_.reset(); }

    // ---- What other people write -----------------------------------------

    void nobodysTextLoadsAPicture()
    {
        start();
        const auto trap = [](const char* where) {
            return QStringLiteral("<img src=\"https://trap.example/%1.png\">x").arg(QLatin1String(where));
        };
        models::Status s = post(QStringLiteral("1"));
        s.account.displayName = trap("name");
        s.account.acct = QStringLiteral("bob@remote.example");
        s.spoilerText = trap("warning");
        models::Poll poll;
        poll.id = QStringLiteral("p");
        poll.expiresAt = QDateTime::currentDateTimeUtc().addDays(1);
        poll.options = {models::PollOption{trap("answer"), 1}, models::PollOption{trap("answer2"), 2}};
        s.poll = poll;
        models::Card card;
        card.url = QUrl(QStringLiteral("https://page.example/"));
        card.title = trap("card");
        card.description = trap("cardtext");
        s.card = card;
        models::StatusEvent event;
        event.name = trap("event");
        event.start = QDateTime::currentDateTimeUtc().addDays(1);
        event.location = trap("place");
        s.event = event;
        s.application = models::StatusApplication{trap("app"), {}};
        models::Status boost = post(QStringLiteral("2"));
        boost.account.displayName = trap("booster");
        boost.reblog = std::make_shared<const models::Status>(s);
        app_->session->settings()->setAlwaysExpandContentWarnings(true);
        show({s, boost});
        app_->eval(QStringLiteral("toast.show('%1')").arg(trap("toast")));
        app_->eval(QStringLiteral("moderationConfirm.name = '%1'; moderationConfirm.open()").arg(trap("dialog")));
        QTest::qWait(300);
        for (const QString& address : app_->network.asked()) {
            QVERIFY2(!address.contains(QLatin1String("trap.example")), qPrintable(address));
        }
    }

    /// The reason Theme.plain() exists: a button's label guesses, loads the
    /// picture, and (Qt 6.12) crashes on the way, having no QML context to
    /// resolve the address in. A stranger's name in "Mute …" was enough.
    void aControlShowsMarkupAsWritten()
    {
        start();
        const auto button = [this](const QString& text) {
            QQmlComponent c(app_->engine.get());
            c.setData(QStringLiteral("import QtQuick\nimport QtQuick.Controls\n"
                                     "Button { text: %1 }").arg(text).toUtf8(),
                      modules_.url(QStringLiteral("Test.qml")));
            auto* item = qobject_cast<QQuickItem*>(c.create());
            QVERIFY2(item != nullptr, qPrintable(c.errorString()));
            item->setParentItem(app_->window->contentItem());
            QTest::qWait(150);
            item->deleteLater();
            QTest::qWait(20);
        };
        button(QStringLiteral("Theme.plain('<img src=\"https://trap.example/plain.png\">')"));
        button(QStringLiteral("Theme.plain('&lt;b <img src=\"https://trap.example/entity.png\">')"));
        QVERIFY(!app_->network.asked().contains(QStringLiteral("https://trap.example/plain.png")));
        QVERIFY(!app_->network.asked().contains(QStringLiteral("https://trap.example/entity.png")));
    }

    void theLinksOfASensitivePostAreCovered()
    {
        start();
        models::Status s = post(QStringLiteral("1"));
        s.sensitive = true;
        models::Card card;
        card.url = QUrl(QStringLiteral("https://page.example/story"));
        card.title = QStringLiteral("A story");
        card.image = QUrl(QStringLiteral("https://page.example/shocking.jpg"));
        card.blurhash = QStringLiteral("LEHV6nWB2yk8pyo0adR*.7kCMdnj");
        s.card = card;
        show({s});
        QTest::qWait(100);
        const QString picture = QStringLiteral("https://page.example/shocking.jpg");
        QVERIFY(!app_->network.asked().contains(picture));
        QQuickItem* cover = app_->named(QStringLiteral("Sensitive — click to show"));
        QVERIFY(cover != nullptr);
        app_->shot(QStringLiteral("sensitive-card"));
        app_->click(cover);
        QTRY_VERIFY(app_->network.asked().contains(picture));
        QVERIFY(app_->opened.isEmpty());   // shown, not followed
    }
};

int main(int argc, char* argv[])
{
    aloha::testing::prepareEnvironment();
    QApplication app(argc, argv);
    const QmlModules modules;
    qputenv("QML_IMPORT_PATH", modules.importPath().toUtf8());
    const platform::LookChoice look = platform::chooseLook(
        {QLibraryInfo::path(QLibraryInfo::QmlImportsPath), modules.importPath()});
    QQuickStyle::setStyle(look.quickStyle);
    qmlRegisterType<FakePlayer>("Aloha.Media", 1, 0, "MpvPlayer");
    // A screen reader is listening. Older versions of Qt tell only the controls
    // there are by now, unless the platform says so itself.
#if QT_VERSION < QT_VERSION_CHECK(6, 10, 0)
    if (QPlatformAccessibility* platform = QGuiApplicationPrivate::platformIntegration()->accessibility()) {
        platform->setActive(true);
    }
#endif
    QAccessible::setActive(true);
    WindowTest test(modules, look);
    const int failed = QTest::qExec(&test, argc, argv);
    aloha::testing::removeTestData();
    return failed;
}

#include "tst_Window.moc"

// SPDX-License-Identifier: GPL-3.0-or-later
// 05 — the main window as a person meets it: every size, both ways to the
// menu, the keyboard, a screen reader, and what other people write in it.
#include "WindowFixture.h"

#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QWheelEvent>
#include <algorithm>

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
    /// QML that complains is QML that is broken somewhere: a binding to
    /// nothing, a component that could not be made.
    void cleanup()
    {
        QStringList complaints;
        if (app_) {
            for (const QString& w : std::as_const(app_->warnings)) {
                const bool known = w.contains(QLatin1String("Error decoding"))        // the pictures are empty here
                                || w.contains(QLatin1String("qrc:/icons/window-256"));   // the app's resource
                if (!known) {
                    complaints.append(w);
                }
            }
        }
        app_.reset();
        QVERIFY2(complaints.isEmpty(), qPrintable(complaints.join(u'\n')));
    }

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

    // ---- 05 §1 — every width -----------------------------------------------

    void aPostOpensAtEveryWidth_data()
    {
        QTest::addColumn<int>("width");
        QTest::addColumn<bool>("beside");
        for (const int width : {480, 700, 900, 1000, 1280}) {
            QTest::addRow("%d", width) << width << (width >= 1000);
        }
    }

    void aPostOpensAtEveryWidth()
    {
        QFETCH(int, width);
        QFETCH(bool, beside);
        start({.size = {width, 760}});
        show({post(QStringLiteral("1")), post(QStringLiteral("2")), post(QStringLiteral("3"))});
        app_->shot(QStringLiteral("list-%1").arg(width));
        // Everything in the toolbar fits.
        for (const QQuickItem* i : WindowApp::items(app_->item(QStringLiteral("toolbar")))) {
            if (i->isVisible() && i->isEnabled() && i->activeFocusOnTab()) {
                QVERIFY2(WindowApp::uncovered(i), qPrintable(WindowApp::accessibleName(const_cast<QQuickItem*>(i))));
            }
        }
        QQuickItem* pane = app_->item(QStringLiteral("threadPane"));
        QQuickItem* list = app_->item(QStringLiteral("timeline"));
        QVERIFY(!pane->isVisible());
        QVERIFY(!app_->item(QStringLiteral("detailColumn"))->isVisible());
        const qreal readingWidth = list->width();

        const auto open = [&] {
            app_->eval(QStringLiteral("window.app.openThread('2')"));
            QTRY_VERIFY(pane->isVisible());
            QTRY_COMPARE(app_->eval(QStringLiteral("window.detailTop")).toString(), QStringLiteral("thread"));
            QTest::qWait(50);
            QVERIFY(WindowApp::uncovered(app_->ofType(QStringLiteral("StatusRow"), pane)));
            QCOMPARE(list->isVisible(), beside);
            if (beside) QVERIFY(list->width() < readingWidth);
        };
        open();
        app_->shot(QStringLiteral("thread-%1").arg(width));
        QQuickItem* back = app_->named(QStringLiteral("Back"), QAccessible::PushButton);
        QCOMPARE(back != nullptr, !beside);
        if (!beside) {
            // It has the content's whole place.
            QCOMPARE(qRound(pane->width()), width - (width >= 700 ? 216 : 0));
            app_->click(back);
            QTRY_VERIFY(!pane->isVisible());
            QVERIFY(list->isVisible());
        } else {
            QQuickItem* close = app_->named(QStringLiteral("Close thread"), QAccessible::Button);
            QVERIFY(close != nullptr);
            app_->click(close);
            QTRY_VERIFY(!pane->isVisible());
            QTRY_VERIFY(!app_->item(QStringLiteral("detailColumn"))->isVisible());
            QTRY_COMPARE(list->width(), readingWidth);
        }
        app_->shot(QStringLiteral("thread-closed-%1").arg(width));
        // Both keys go back too.
        for (const auto& key : {QPair<Qt::Key, Qt::KeyboardModifiers>{Qt::Key_Escape, {}},
                                QPair<Qt::Key, Qt::KeyboardModifiers>{Qt::Key_Left, Qt::AltModifier}}) {
            open();
            QTest::keyClick(app_->window, key.first, key.second);
            QTRY_COMPARE(app_->eval(QStringLiteral("window.detailTop")).toString(), QString());
            QVERIFY(!pane->isVisible());
            QVERIFY(!app_->item(QStringLiteral("detailColumn"))->isVisible());
            QVERIFY(list->isVisible());
        }
    }

    void followingInEitherPaneUpdatesTheOtherWithoutReloading()
    {
        start({.size = {1280, 760}});
        app_->eval(QStringLiteral("window.showMode(10)"));
        auto* suggestions = app_->session->search()->suggestions();
        QTRY_VERIFY(suggestions->rowCount() > 0);
        const QString id = suggestions->accountIdAt(0);
        const auto findRow = [&]() -> QQuickItem* {
            for (auto* item : WindowApp::items(app_->window->contentItem())) {
                if (item->isVisible() && WindowApp::isType(item, QStringLiteral("AccountRow"))
                    && item->property("accountId").toString() == id) return item;
            }
            return nullptr;
        };
        const auto button = [](QQuickItem* pane, const QString& text) -> QQuickItem* {
            if (!pane) return nullptr;
            for (auto* item : WindowApp::items(pane)) {
                if (item->isVisible() && item->property("text").toString() == text
                    && WindowApp::accessibleRole(item) == QAccessible::PushButton) return item;
            }
            return nullptr;
        };
        QTRY_VERIFY(findRow() && findRow()->property("relationshipKnown").toBool());
        app_->session->openProfile(id);
        QQuickItem* profile = app_->item(QStringLiteral("profilePane"));
        QTRY_VERIFY(button(profile, QStringLiteral("Follow")) != nullptr);
        app_->click(button(profile, QStringLiteral("Follow")));
        QTRY_VERIFY(findRow() && findRow()->property("following").toBool());
        QTRY_VERIFY(button(findRow(), QStringLiteral("Following")) != nullptr);
        app_->click(button(findRow(), QStringLiteral("Following")));
        QTRY_VERIFY(button(profile, QStringLiteral("Follow")) != nullptr);
        QTRY_VERIFY(findRow() && !findRow()->property("following").toBool());
        QTRY_COMPARE(app_->server.requestsTo("POST", QStringLiteral("/accounts/") + id + QStringLiteral("/unfollow")).size(), 1);

        app_->eval(QStringLiteral("window.showMode(0)"));
        app_->eval(QStringLiteral("window.showMode(10)"));
        QTRY_VERIFY(findRow() && findRow()->property("relationshipKnown").toBool());
        QVERIFY(!findRow()->property("following").toBool());
    }

    void aPostOpensFromAProfile_data() { aPostOpensAtEveryWidth_data(); }
    void aPostOpensFromAProfile()
    {
        QFETCH(int, width);
        QFETCH(bool, beside);
        start({.size = {width, 760}});
        QQuickItem* pane = app_->item(QStringLiteral("threadPane"));
        QQuickItem* profile = app_->item(QStringLiteral("profilePane"));
        app_->session->openProfile(QStringLiteral("2"));
        QTRY_VERIFY(profile->isVisible());
        // Visibility can change before RowLayout has polished its geometry.
        // Wait for the actual content width instead of sleeping for 200 ms.
        const int contentWidth = width - (width >= 700 ? 216 : 0);
        if (!beside) {
            QTRY_COMPARE(qRound(profile->width()), contentWidth);
        } else {
            QTRY_VERIFY(profile->width() > 0);
        }
        QTRY_VERIFY(profile->height() > 0);
        app_->shot(QStringLiteral("profile-%1").arg(width));
        app_->session->openThread(app_->timeline.statusIdAt(0));
        QTRY_VERIFY(pane->isVisible());
        QTRY_VERIFY(pane->width() > 0 && pane->height() > 0);
        if (!beside) {
            QTRY_COMPARE(qRound(pane->width()), contentWidth);
        }
        const auto statusRow = [&] { return app_->ofType(QStringLiteral("StatusRow"), pane); };
        QTRY_VERIFY(statusRow() != nullptr && WindowApp::uncovered(statusRow()));
        QTRY_VERIFY(!profile->isVisible());
        QTest::keyClick(app_->window, Qt::Key_Escape);
        QTRY_VERIFY(profile->isVisible());   // back where it came from
        QTRY_VERIFY(profile->width() > 0 && profile->height() > 0);
        if (!beside) {
            QTRY_COMPARE(qRound(profile->width()), contentWidth);
        }
        QTRY_VERIFY(!pane->isVisible());
        QTest::keyClick(app_->window, Qt::Key_Escape);
        QTRY_VERIFY(!profile->isVisible());
        QTRY_VERIFY(app_->item(QStringLiteral("timeline"))->isVisible());
    }

    void aLongDirectConversationOpensAtTheNewestMessage()
    {
        start({.size = {900, 760}});
        app_->eval(QStringLiteral("window.showMode(sidebar.messagesMode)"));
        const auto findMessages = [this]() -> QQuickItem* {
            for (QQuickItem* item : WindowApp::items(app_->window->contentItem())) {
                if (item->objectName() == QLatin1String("conversationMessages")) {
                    return item;
                }
            }
            return nullptr;
        };
        QTRY_VERIFY(findMessages() != nullptr);
        QQuickItem* messages = findMessages();
        auto* chat = app_->session->chat();
        chat->startNew(QStringLiteral("@bob"), QStringLiteral("Bob"));
        QTRY_VERIFY(messages->isVisible());
        QCOMPARE(messages->property("count").toInt(), 0);
        const QJsonObject account{{QStringLiteral("id"), QStringLiteral("2")},
                                  {QStringLiteral("username"), QStringLiteral("bob")}};
        const auto status = [&account](int i) {
            return QJsonObject{{QStringLiteral("id"), QString::number(i)},
                               {QStringLiteral("visibility"), QStringLiteral("direct")},
                               {QStringLiteral("account"), account},
                               {QStringLiteral("content"), QStringLiteral("<p>%1</p>").arg(QStringLiteral("Message ").repeated(i % 25 + 1))}};
        };
        QJsonArray history;
        for (int i = 1; i <= 1000; ++i) {
            history.append(status(i));
        }
        app_->server.answerNext("GET", QStringLiteral("/api/v1/statuses/1001"), 200,
                                QJsonDocument(status(1001)).toJson());
        const QJsonObject context{{QStringLiteral("ancestors"), history},
                                  {QStringLiteral("descendants"), QJsonArray()}};
        app_->server.answerNext("GET", QStringLiteral("/api/v1/statuses/1001/context"), 200,
                                QJsonDocument(context).toJson());
        chat->openConversation(QStringLiteral("Bob"), QStringLiteral("@bob"), QStringLiteral("1001"));
        QTRY_VERIFY(!chat->loading());
        QTRY_COMPARE(messages->property("count").toInt(), 1001);
        QTRY_VERIFY(messages->property("atYEnd").toBool());
        chat->setDraft(QStringLiteral("A reply"));
        QTRY_VERIFY(messages->property("atYEnd").toBool());
        const QSizeF beforeResize = messages->size();
        app_->window->resize(760, 700);
        // The window's native size changes immediately, but the QML layout
        // is polished asynchronously. atYEnd may still describe the old
        // viewport, and its scrollbar can still be outside the new window.
        QTRY_VERIFY(messages->width() < beforeResize.width()
                    && messages->height() < beforeResize.height());
        QTRY_VERIFY(messages->property("atYEnd").toBool());

        // Scrollbar drags write contentY without necessarily emitting
        // Flickable movement signals. Resizing must not pull the reader
        // away from older messages and back to the newest one.
        auto* bar = messages->findChild<QQuickItem*>(QStringLiteral("conversationMessageScrollBar"));
        QVERIFY(bar != nullptr);
        QTRY_VERIFY(bar->width() > 0 && bar->height() > 0);
        auto* slider = bar->property("contentItem").value<QQuickItem*>();
        QVERIFY(slider != nullptr);
        const auto thumbCenter = [slider] {
            return slider->mapToScene(QPointF(slider->width() / 2, slider->height() / 2)).toPoint();
        };
        QTRY_VERIFY(slider->width() > 0 && slider->height() > 0);
        QTRY_VERIFY(QRect(QPoint{}, app_->window->size()).contains(thumbCenter()));
        const auto thumb = thumbCenter();
        const auto older = thumb - QPoint(0, qRound(bar->height() / 3));
        QVERIFY(QRect(QPoint{}, app_->window->size()).contains(older));
        QTest::mouseMove(app_->window, thumb);
        QTest::mousePress(app_->window, Qt::LeftButton, Qt::NoModifier, thumb);
        QVERIFY(bar->property("pressed").toBool());
        for (int step = 1; step <= 6; ++step) {
            QTest::mouseMove(app_->window, thumb + (older - thumb) * step / 6, 30);
        }
        QTest::mouseRelease(app_->window, Qt::LeftButton, Qt::NoModifier, older);
        QTRY_VERIFY(!messages->property("atYEnd").toBool());
        QVERIFY(!messages->property("atNewest").toBool());
        const qreal height = messages->height();
        app_->window->resize(780, 660);
        QTRY_VERIFY(messages->height() != height);
        QTest::qWait(100); // allow the coalesced re-anchor to run, if queued
        QVERIFY(!messages->property("atYEnd").toBool());

        chat->close();
        QTRY_VERIFY(!messages->isVisible());
        chat->startNew(QStringLiteral("@carol"), QStringLiteral("Carol"));
        QTRY_VERIFY(messages->isVisible());
        QCOMPARE(messages->property("count").toInt(), 0);
    }

    void aPostThatCannotBeLoadedSaysSo()
    {
        start({.size = {480, 760}});
        app_->server.setOffline(true);
        app_->session->openThread(QStringLiteral("no-such-post"));
        QQuickItem* pane = app_->item(QStringLiteral("threadPane"));
        QTRY_VERIFY(!app_->thread.error().isEmpty());
        QVERIFY(pane->isVisible());
        app_->shot(QStringLiteral("thread-error"));
        QQuickItem* back = app_->named(QStringLiteral("Back"), QAccessible::PushButton);
        QVERIFY(back != nullptr);
        app_->click(back);
        QTRY_VERIFY(!pane->isVisible());
        QVERIFY(app_->thread.error().isEmpty());
    }

    void aWideUncachedThreadCanBeDismissedBeforeLoadingOrAfterError()
    {
        start({.size = {1280, 760}});
        app_->server.setSilent(QStringLiteral("/statuses/"));
        app_->session->openThread(QStringLiteral("no-such-post"));
        QTRY_VERIFY(app_->thread.loading());
        QTRY_VERIFY(app_->item(QStringLiteral("detailColumn"))->isVisible());
        QQuickItem* close = app_->named(QStringLiteral("Close thread"), QAccessible::Button);
        QVERIFY(close != nullptr);
        app_->click(close);
        QTRY_VERIFY(!app_->item(QStringLiteral("detailColumn"))->isVisible());
        app_->server.setSilent({});
        QTest::qWait(100);
        QVERIFY(!app_->item(QStringLiteral("detailColumn"))->isVisible());

        app_->server.setOffline(true);
        app_->session->openThread(QStringLiteral("no-such-post"));
        QTRY_VERIFY(!app_->thread.error().isEmpty());
        QTRY_VERIFY(app_->item(QStringLiteral("detailColumn"))->isVisible());
        close = app_->named(QStringLiteral("Close thread"), QAccessible::Button);
        QVERIFY(close != nullptr);
        app_->click(close);
        QTRY_VERIFY(!app_->item(QStringLiteral("detailColumn"))->isVisible());
        QVERIFY(app_->thread.error().isEmpty());
        QVERIFY(app_->item(QStringLiteral("timeline"))->isVisible());
    }

    void theSidebarOpensOverANarrowWindow()
    {
        start({.size = {480, 760}});
        QQuickItem* sidebar = app_->item(QStringLiteral("sidebar"));
        QVERIFY(!sidebar->isVisible());
        QQuickItem* button = app_->named(QStringLiteral("Show sidebar"), QAccessible::PushButton);
        QVERIFY(button != nullptr);
        QVERIFY(WindowApp::uncovered(button));
        app_->click(button);
        QTRY_VERIFY(sidebar->isVisible());
        QTest::qWait(300);
        app_->shot(QStringLiteral("sidebar-480"));
        QTest::keyClick(app_->window, Qt::Key_Escape);
        QTRY_VERIFY(!sidebar->isVisible());

        // Choosing a place closes it, and what was pushed over the content.
        app_->session->openThread(app_->timeline.statusIdAt(0));
        QTRY_VERIFY(app_->item(QStringLiteral("threadPane"))->isVisible());
        app_->eval(QStringLiteral("window.runAction('view.sidebar')"));
        QTRY_VERIFY(sidebar->isVisible());
        QTest::qWait(300);
        app_->click(app_->named(QStringLiteral("Discover"), QAccessible::NoRole));
        QTRY_VERIFY(!sidebar->isVisible());
        QCOMPARE(sidebar->property("currentMode").toInt(), sidebar->property("discoverMode").toInt());
        QVERIFY(!app_->item(QStringLiteral("threadPane"))->isVisible());

        // There is room again: it is a column once more.
        app_->window->resize(900, 760);
        QTRY_VERIFY(sidebar->isVisible());
        QCOMPARE(qRound(sidebar->width()), 216);
        QVERIFY(app_->named(QStringLiteral("Show sidebar")) == nullptr);
    }

    // ---- 05 §2 — signing in ------------------------------------------------

    void theSignInScreenLeavesTheWindowUsable_data() { aPostOpensAtEveryWidth_data(); }
    void theSignInScreenLeavesTheWindowUsable()
    {
        QFETCH(int, width);
        start({.signedIn = false, .size = {width, 760}});
        QTest::qWait(100);
        app_->shot(QStringLiteral("signin-%1").arg(width));
        QVERIFY(app_->item(QStringLiteral("inlineSignIn"))->isVisible());

        // Tab reaches only what can be seen and clicked.
        QTest::keyClick(app_->window, Qt::Key_Tab);
        QSet<QQuickItem*> seen;
        while (QQuickItem* on = app_->window->activeFocusItem()) {
            if (seen.contains(on)) {
                break;
            }
            seen.insert(on);
            QVERIFY2(on == app_->window->contentItem() || WindowApp::uncovered(on),
                     qPrintable(WindowApp::accessibleName(on)));
            QTest::keyClick(app_->window, Qt::Key_Tab);
        }
        QVERIFY(!seen.isEmpty());
        QVERIFY(app_->named(QStringLiteral("New post")) == nullptr);

        if (!look_.headerBar) {
            return;
        }
        // GNOME: the window's own buttons, its menu and a place to drag it by.
        QQuickItem* close = app_->named(QStringLiteral("Close"), QAccessible::PushButton);
        QVERIFY(close != nullptr);
        QVERIFY(WindowApp::uncovered(close));
        QQuickItem* menu = app_->named(QStringLiteral("Main Menu"));
        QVERIFY(menu != nullptr);
        QVERIFY(WindowApp::uncovered(menu));
        app_->click(menu);
        QTRY_VERIFY(app_->named(QStringLiteral("File")) != nullptr);
        QTest::keyClick(app_->window, Qt::Key_Escape);
        QQuickItem* bar = app_->ofType(QStringLiteral("HeaderBarArea"), app_->item(QStringLiteral("toolbar")));
        QVERIFY(bar != nullptr);
        QCOMPARE(qRound(bar->width()), width - (width >= 700 ? 216 : 0));
        QSignalSpy closing(app_->window, SIGNAL(visibleChanged(bool)));
        QTest::qWait(200);
        app_->click(close);
        QTRY_VERIFY(!closing.isEmpty());
    }

    // ---- 12 §3 — the keyboard ----------------------------------------------

    /// Goes round `window` with Tab: everything it stops at can be seen, and
    /// a screen reader has a name and a role for it. Returns the names.
    QStringList goRound(QQuickWindow* window, int most = 400)
    {
        QStringList names;
        QSet<QQuickItem*> seen;
        for (int i = 0; i < most; ++i) {
            QTest::keyClick(window, Qt::Key_Tab);
            QQuickItem* on = window->activeFocusItem();
            if (on == nullptr || seen.contains(on)) {
                break;
            }
            seen.insert(on);
            const QString name = WindowApp::accessibleName(on);
            QString what = u'"' + name + u'"';
            for (const QQuickItem* p = on; p != nullptr; p = p->parentItem()) {
                what += u' ' + QString::fromLatin1(p->metaObject()->className());
            }
            const bool list = on->inherits("QQuickItemView");   // the rows have the names
            if (name.isEmpty() && !list) {
                QTest::qFail(qPrintable(QStringLiteral("no name: ") + what), __FILE__, __LINE__);
            }
            if (WindowApp::accessibleRole(on) == QAccessible::NoRole && !list) {
                QTest::qFail(qPrintable(QStringLiteral("no role: ") + what), __FILE__, __LINE__);
            }
            if (!on->isVisible()) {
                QTest::qFail(qPrintable(QStringLiteral("not shown: ") + what), __FILE__, __LINE__);
            }
            names.append(name);
        }
        return names;
    }

    void tabGoesEverywhere_data()
    {
        QTest::addColumn<int>("mode");
        const QStringList modes{QStringLiteral("home"), QStringLiteral("activities"), QStringLiteral("photos"),
                                QStringLiteral("videos"), QStringLiteral("shorts"), QStringLiteral("audio"),
                                QStringLiteral("search"), QStringLiteral("messages"), QStringLiteral("lists"),
                                QStringLiteral("news"), QStringLiteral("discover")};
        for (int i = 0; i < modes.size(); ++i) {
            QTest::addRow("%s", qPrintable(modes.at(i))) << i;
        }
    }
    void tabGoesEverywhere()
    {
        QFETCH(int, mode);
        start({}, [](auto& server) { server.setNotificationCount(6); });
        app_->eval(QStringLiteral("window.showMode(%1)").arg(mode));
        QTest::qWait(300);
        const QStringList names = goRound(app_->window);
        QVERIFY2(names.contains(QStringLiteral("My Feed")), qPrintable(names.join(u'\n')));
        QVERIFY(!names.contains(QStringLiteral("Settings")));   // in the account menu
        QVERIFY(names.contains(QStringLiteral("alice @alice@cloud.example, account menu")));
        QVERIFY(QTest::currentTestFailed() || names.size() > 12);
        app_->shot(QStringLiteral("mode-%1").arg(mode));
    }

    /// The web app's order, from the top; and each row opens its own page.
    void theSidebarListsThePagesInOrder()
    {
        start();
        QQuickItem* sidebar = app_->item(QStringLiteral("sidebar"));
        const QList<std::pair<QString, int>> pages{
            {QStringLiteral("My Feed"), 0},         {QStringLiteral("Photos"), 2},   {QStringLiteral("Videos"), 3},
            {QStringLiteral("Shorts"), 4},          {QStringLiteral("Activities"), 1},
            {QStringLiteral("Direct messages"), 7}, {QStringLiteral("Discover"), 10}, {QStringLiteral("Search"), 6},
            {QStringLiteral("Lists"), 8}};
        app_->shot(QStringLiteral("sidebar-order"));
        double above = 0;
        for (const auto& [name, mode] : pages) {
            QQuickItem* row = nullptr;
            for (QQuickItem* i : WindowApp::items(sidebar)) {
                if (i->isVisible() && WindowApp::accessibleRole(i) == QAccessible::Button
                    && (WindowApp::accessibleName(i) == name
                        || WindowApp::accessibleName(i).startsWith(name + QStringLiteral(", ")))) {
                    row = i;
                    break;
                }
            }
            QVERIFY2(row != nullptr, qPrintable(name));
            const double y = row->mapToScene({}).y();
            QVERIFY2(y > above, qPrintable(name));
            above = y;
            app_->click(row);
            QCOMPARE(sidebar->property("currentMode").toInt(), mode);
        }
    }

    /// What is kept between launches is the page, not its place in the list.
    void theKeptPageOpensAgain()
    {
        start();
        QQuickItem* sidebar = app_->item(QStringLiteral("sidebar"));
        app_->session->settings()->setRestorePlace(true);
        for (const auto& [name, mode] : {std::pair{QStringLiteral("Activities"), 1}, std::pair{QStringLiteral("Search"), 6},
                                         std::pair{QStringLiteral("Discover"), 10}}) {
            app_->session->settings()->setPlace(QStringLiteral("mode"), mode);
            app_->eval(QStringLiteral("window.placeRestored = false"));
            app_->eval(QStringLiteral("window.restorePlace()"));
            QCOMPARE(sidebar->property("currentMode").toInt(), mode);
            QCOMPARE(app_->eval(QStringLiteral("sidebar.modes[sidebar.currentMode].name")).toString(), name);
        }
    }

    // A cold start can have no cached posts. A saved DM page must not
    // steal navigation after the reader picks a feed, even My Feed again.
    void delayedStartupRestoreRespectsNavigation_data()
    {
        QTest::addColumn<QString>("selection");
        QTest::addColumn<QString>("source");
        QTest::addColumn<int>("expectedMode");
        QTest::newRow("passive-startup") << QString() << QStringLiteral("home") << 7;
        QTest::newRow("local") << QStringLiteral("Local") << QStringLiteral("local") << 0;
        QTest::newRow("global") << QStringLiteral("Global") << QStringLiteral("federated") << 0;
        QTest::newRow("same-source") << QStringLiteral("My Feed") << QStringLiteral("home") << 0;
        QTest::newRow("same-sidebar") << QStringLiteral("sidebar") << QStringLiteral("home") << 0;
        QTest::newRow("already-queued") << QStringLiteral("queued") << QStringLiteral("local") << 0;
    }

    void delayedStartupRestoreRespectsNavigation()
    {
        QFETCH(QString, selection);
        QFETCH(QString, source);
        QFETCH(int, expectedMode);
        app_ = std::make_unique<WindowApp>(modules_, look_, WindowApp::Options{}, [](auto& server) {
            server.setSilent(QStringLiteral("/timelines/"));
        });
        QVERIFY(app_->window != nullptr);
        QVERIFY(QTest::qWaitForWindowExposed(app_->window));
        QTRY_VERIFY(app_->session->signedIn());
        QCOMPARE(app_->timeline.rowCount(), 0);
        QVERIFY(!app_->window->property("placeRestored").toBool());
        app_->session->settings()->setRestorePlace(true);
        app_->session->settings()->setPlace(QStringLiteral("mode"), 7);
        if (selection == QLatin1String("queued")) {
            // CountChanged has scheduled restorePlace for a later event-loop
            // turn; the real switcher signal is delivered before that turn.
            app_->timeline.setStatuses({post(QStringLiteral("99"))});
            app_->eval(QStringLiteral("sourceSwitcher.chosen('local')"));
            QCOMPARE(app_->session->source(), source);
        } else if (!selection.isEmpty()) {
            QQuickItem* control = nullptr;
            if (selection == QLatin1String("sidebar")) {
                QTRY_VERIFY((control = app_->named(QStringLiteral("My Feed"), QAccessible::Button)) != nullptr);
            } else {
                QTRY_VERIFY((control = app_->named(selection, QAccessible::PageTab)) != nullptr);
            }
            if (selection == QLatin1String("Global")) {
                // The rightmost segment can start clipped by SourceSwitcher's
                // horizontal Flickable on a wider platform font. Accessibility
                // visibility alone does not mean its centre can be clicked.
                // Focus reveals the segment; Return exercises its real keyboard
                // handler, independent of platform toolbar geometry.
                control->forceActiveFocus(Qt::TabFocusReason);
                QTRY_VERIFY(control->hasActiveFocus());
                QTest::keyClick(app_->window, Qt::Key_Return);
            } else {
                app_->click(control);
            }
            QTRY_COMPARE(app_->session->source(), source);
            QVERIFY(app_->window->property("placeRestored").toBool());
        }
        app_->server.setSilent({});
        QTRY_VERIFY(app_->timeline.rowCount() > 0);
        QTRY_VERIFY(app_->window->property("placeRestored").toBool());
        QCOMPARE(app_->item(QStringLiteral("sidebar"))->property("currentMode").toInt(), expectedMode);
        QCOMPARE(app_->session->source(), source);
    }

    void thePrimaryMenuContainsTheActionTable_data()
    {
        QTest::addColumn<int>("width");
        QTest::newRow("wide") << 900;
        QTest::newRow("compact") << 480;
    }

    /// Each row recreates the GNOME window/engine; custom-style menu objects
    /// must keep their actual type and every entry from the shared action table.
    void thePrimaryMenuContainsTheActionTable()
    {
        if (!look_.primaryMenu) {
            return;
        }
        QFETCH(int, width);
        start({.size = {width, 760}});
        const auto at = [](QObject* scope, const char* method, int index) {
            QQmlExpression expression(QQmlEngine::contextForObject(scope), scope,
                                      QStringLiteral("%1(%2)").arg(QLatin1String(method)).arg(index));
            return expression.evaluate().value<QObject*>();
        };
        QQuickItem* button = app_->named(QStringLiteral("Main Menu"));
        QVERIFY(button != nullptr);
        QObject* menu = button->findChild<QObject*>(QStringLiteral("primaryMenuPopup"));
        QVERIFY(menu != nullptr);
        const QStringList menus = app_->menu.menus();
        QCOMPARE(menu->property("count").toInt(), menus.size());
        for (int i = 0; i < menus.size(); ++i) {
            QObject* submenu = at(menu, "menuAt", i);
            QVERIFY(submenu != nullptr);
            QCOMPARE(submenu->property("title").toString(), app_->menu.menuTitle(menus[i]));
            int index = 0;
            for (const QVariant& value : app_->menu.entries(menus[i])) {
                const QVariantMap entry = value.toMap();
                if (entry.value(QStringLiteral("separator")).toBool()) {
                    QVERIFY(at(submenu, "itemAt", index) != nullptr);
                    QVERIFY(at(submenu, "actionAt", index++) == nullptr);
                }
                QObject* action = at(submenu, "actionAt", index++);
                QVERIFY(action != nullptr);
                QCOMPARE(action->property("actionId").toString(), entry.value(QStringLiteral("id")).toString());
                QCOMPARE(action->property("text").toString(), entry.value(QStringLiteral("title")).toString());
                QCOMPARE(action->property("enabled").toBool(), entry.value(QStringLiteral("enabled")).toBool());
            }
            QCOMPARE(submenu->property("count").toInt(), index);
        }
    }

    void theAccountMenuIsInOrder()
    {
        start();
        app_->eval(QStringLiteral("sidebar.openAccountMenu()"));
        QTRY_VERIFY(app_->named(QStringLiteral("My profile")) != nullptr);
        QTest::qWait(200);
        app_->shot(QStringLiteral("account-menu"));
        double above = 0;
        for (const char* name : {"My profile", "Follow requests", "Your lists", "Turn on Focus mode", "Settings…", "Add account…",
                                 "Sign out…"}) {
            QQuickItem* entry = app_->named(QString::fromUtf8(name), QAccessible::MenuItem);
            QVERIFY2(entry != nullptr, name);
            const double y = entry->mapToScene({}).y();
            QVERIFY2(y > above, name);
            above = y;
        }
        app_->desktop->setFocusMode(true);
        QTRY_VERIFY(app_->named(QStringLiteral("Turn off Focus mode"), QAccessible::MenuItem) != nullptr);
        app_->desktop->setFocusMode(false);
        QTRY_VERIFY(app_->named(QStringLiteral("Turn on Focus mode"), QAccessible::MenuItem) != nullptr);
    }

    void theActivitiesFiltersAreInOrder()
    {
        start();
        app_->eval(QStringLiteral("window.showMode(1)"));
        // They wrap where the font is wide: the next one is further along, or a line down.
        QPointF before;
        for (const char* name : {"All", "Mentions", "Favorites", "Boosts", "Follows", "Polls", "Edits"}) {
            QQuickItem* chip = nullptr;
            QTRY_VERIFY2((chip = app_->named(QString::fromUtf8(name), QAccessible::RadioButton)) != nullptr, name);
            const auto place = [chip] { return chip->mapToScene({}); };
            QTRY_VERIFY2(place().y() > before.y() || (place().y() == before.y() && place().x() > before.x()), name);
            before = place();
        }
    }

    void theSidebarIsWalkedWithTheArrows()
    {
        start();
        QQuickItem* photos = app_->named(QStringLiteral("Photos"), QAccessible::Button);
        QVERIFY(photos != nullptr);
        QQuickItem* home = app_->named(QStringLiteral("My Feed"), QAccessible::Button);
        QVERIFY(home != nullptr);
        home->forceActiveFocus(Qt::TabFocusReason);
        app_->shot(QStringLiteral("sidebar-ring"));
        QTest::keyClick(app_->window, Qt::Key_Down);
        QCOMPARE(app_->window->activeFocusItem(), photos);
        QCOMPARE(app_->item(QStringLiteral("sidebar"))->property("currentMode").toInt(), 0);
        QTest::keyClick(app_->window, Qt::Key_Return);
        QCOMPARE(app_->item(QStringLiteral("sidebar"))->property("currentMode").toInt(), 2);
        // A screen reader's press does the same.
        QAccessible::queryAccessibleInterface(home)->actionInterface()->doAction(
            QAccessibleActionInterface::pressAction());
        QTRY_COMPARE(app_->item(QStringLiteral("sidebar"))->property("currentMode").toInt(), 0);
    }

    void aContentWarningOpensWithTheKeyboard()
    {
        start();
        models::Status s = post(QStringLiteral("1"));
        s.spoilerText = QStringLiteral("spiders");
        s.content = QStringLiteral("<p>eight legs</p>");
        s.sensitive = true;
        models::MediaAttachment m;
        m.id = QStringLiteral("m");
        m.url = QUrl(QStringLiteral("https://cloud.example/spider.jpg"));
        m.description = QStringLiteral("a big spider");
        s.attachments = {m};
        show({s});
        QQuickItem* row = app_->ofType(QStringLiteral("StatusRow"), app_->item(QStringLiteral("timeline")));
        QVERIFY(row != nullptr);
        // Folded: the warning is said, what it hides is not.
        QVERIFY(WindowApp::accessibleName(row).contains(QStringLiteral("Content warning: spiders")));
        QVERIFY(!WindowApp::accessibleName(row).contains(QStringLiteral("eight legs")));
        QVERIFY(app_->named(QStringLiteral("a big spider")) == nullptr);
        QQuickItem* show = app_->named(QStringLiteral("Show"), QAccessible::Button);
        QVERIFY(show != nullptr);
        show->forceActiveFocus(Qt::TabFocusReason);
        QTest::keyClick(app_->window, Qt::Key_Space);
        QTRY_VERIFY(WindowApp::accessibleName(row).contains(QStringLiteral("eight legs")));
        QVERIFY(app_->thread.focusedStatusId().isEmpty());   // and it did not open the post
        QTest::qWait(50);
        QQuickItem* cover = app_->named(QStringLiteral("Sensitive content. Show"), QAccessible::Button);
        QVERIFY(cover != nullptr);
        app_->shot(QStringLiteral("cw-open"));
        cover->forceActiveFocus(Qt::TabFocusReason);
        QTest::keyClick(app_->window, Qt::Key_Return);
        QTRY_VERIFY(app_->named(QStringLiteral("a big spider")) != nullptr);

        // With a click it is the same, and the post stays closed.
        QQuickItem* hide = app_->named(QStringLiteral("Hide"), QAccessible::Button);
        QVERIFY(hide != nullptr);
        QVERIFY(WindowApp::uncovered(hide));
        app_->shot(QStringLiteral("cw-revealed"));
        app_->click(hide);
        QTRY_VERIFY(!WindowApp::accessibleName(row).contains(QStringLiteral("eight legs")));
        QTest::qWait(50);
        QVERIFY(app_->thread.focusedStatusId().isEmpty());

        // And with X, on the post J is on; Post, Open is for it as well.
        app_->item(QStringLiteral("timeline"))->forceActiveFocus();
        QTest::keyClick(app_->window, Qt::Key_J);
        QTest::keyClick(app_->window, Qt::Key_X);
        QTRY_VERIFY(WindowApp::accessibleName(row).contains(QStringLiteral("eight legs")));
        QVERIFY(app_->menu.isEnabled(QStringLiteral("post.open")));
        app_->menu.trigger(QStringLiteral("post.open"));
        QTRY_COMPARE(app_->thread.focusedStatusId(), QStringLiteral("1"));
    }

    void jAndKKeepThePostInView()
    {
        start({.size = {1180, 500}});
        QQuickItem* list = app_->item(QStringLiteral("timeline"));
        list->forceActiveFocus();
        for (int i = 0; i < 9; ++i) {
            QTest::keyClick(app_->window, Qt::Key_J);
        }
        QCOMPARE(list->property("currentIndex").toInt(), 8);
        auto* row = list->property("currentItem").value<QQuickItem*>();
        QVERIFY(row != nullptr);
        const double top = row->mapToItem(list, QPointF()).y();
        QVERIFY2(top >= 0 && top + row->height() <= list->height() + 1, qPrintable(QString::number(top)));
    }

    /// A click in a post is for what was clicked, not for the post too.
    void aClickInAPostStaysThere()
    {
        start();
        models::Status s = post(QStringLiteral("1"));
        models::Poll poll;
        poll.id = QStringLiteral("p");
        poll.expiresAt = QDateTime::currentDateTimeUtc().addDays(1);
        poll.options = {models::PollOption{QStringLiteral("Tea"), 1}, models::PollOption{QStringLiteral("Coffee"), 2}};
        s.poll = poll;
        s.editedAt = QDateTime::currentDateTimeUtc();
        s.reactions = {models::Reaction{QStringLiteral("🎉"), 2, false, {}}};
        models::MediaAttachment m;
        m.id = QStringLiteral("m");
        m.url = QUrl(QStringLiteral("https://cloud.example/tea.jpg"));
        m.description = QStringLiteral("a cup");
        s.attachments = {m};
        show({s});
        app_->shot(QStringLiteral("post-parts"));
        for (const QString& name : {QStringLiteral("Tea"), QStringLiteral("🎉, 2"), QStringLiteral("Edited"),
                                    QStringLiteral("a cup"), QStringLiteral("Bookmark")}) {
            QQuickItem* part = app_->named(name);
            QVERIFY2(part != nullptr, qPrintable(name));
            app_->click(part);
            QTest::qWait(80);
            QVERIFY2(app_->thread.focusedStatusId().isEmpty(), qPrintable(name));
            if (name == QLatin1String("Edited")) {
                QTRY_VERIFY(app_->eval(QStringLiteral("editHistoryDialog.visible")).toBool());
            } else if (name == QLatin1String("a cup")) {
                QTRY_VERIFY(app_->eval(QStringLiteral("mediaViewer.open")).toBool());
            }
            app_->eval(QStringLiteral("mediaViewer.close(); editHistoryDialog.close()"));
            QTest::qWait(250);
        }
        // The body opens the post.
        QQuickItem* row = app_->ofType(QStringLiteral("StatusRow"), app_->item(QStringLiteral("timeline")));
        QQuickItem* tea = app_->named(QStringLiteral("Tea"));   // the text ends just above it, in any font
        QVERIFY(tea != nullptr);
        const double y = row->mapFromItem(tea, QPointF()).y() - 8;
        QTest::mouseClick(app_->window, Qt::LeftButton, {}, row->mapToScene(QPointF(row->width() - 20, y)).toPoint());
        QTRY_COMPARE(app_->thread.focusedStatusId(), QStringLiteral("1"));
    }

    void aFilteredPostIsNotReadOut()
    {
        start();
        models::Status s = post(QStringLiteral("1"));
        s.content = QStringLiteral("<p>the ending</p>");
        models::FilterV2 films;
        films.title = QStringLiteral("films");
        films.action = models::FilterAction::Warn;
        films.contexts = {models::FilterContext::HomeTimeline};
        films.statusIds = {s.id};
        app_->timeline.setFilters({films});
        show({s});
        QQuickItem* row = app_->ofType(QStringLiteral("StatusRow"), app_->item(QStringLiteral("timeline")));
        QVERIFY(row != nullptr);
        QVERIFY2(WindowApp::accessibleName(row).contains(QStringLiteral("Filtered: films")),
                 qPrintable(WindowApp::accessibleName(row)));
        QVERIFY(!WindowApp::accessibleName(row).contains(QStringLiteral("the ending")));
    }

    void closingMediaViewerReleasesTheOriginalPicture()
    {
        start();
        QTemporaryDir images;
        QVERIFY(images.isValid());
        QImage photo(4096, 3072, QImage::Format_RGB32);
        photo.fill(Qt::blue);
        const QString path = images.filePath(QStringLiteral("original.png"));
        QVERIFY(photo.save(path));
        photo = {};
        const QString url = QString::fromLatin1(QUrl::fromLocalFile(path).toEncoded());
        const QString open = QStringLiteral(
            "mediaViewer.show([{url: '%1', description: 'Photo', isVideo: false, animated: false}], 0, 'Bob')")
            .arg(url);
        QObject* loader = app_->window->findChild<QObject*>(QStringLiteral("mediaViewerPictureLoader"));
        QVERIFY(loader != nullptr);
        for (int visit = 0; visit < 2; ++visit) {
            app_->eval(open);
            QTRY_VERIFY(loader->property("item").value<QObject*>() != nullptr);
            QPointer<QObject> picture = loader->property("item").value<QObject*>();
            QTRY_COMPARE(picture->property("status").toInt(), 1); // Image.Ready
            QCOMPARE(picture->property("sourceSize").toSize(), QSize(4096, 3072));
            QCOMPARE(picture->property("cache").toBool(), false);

            app_->eval(QStringLiteral("mediaViewer.close()"));
            QTRY_VERIFY(loader->property("item").value<QObject*>() == nullptr);
            QTRY_VERIFY(picture.isNull());
            QCOMPARE(app_->eval(QStringLiteral("mediaViewer.attachments.length")).toInt(), 0);
            QVERIFY(app_->eval(QStringLiteral("mediaViewer.authorName")).toString().isEmpty());
        }
    }

    void escapeClosesTheTopLayerFirst()
    {
        start({.size = {900, 760}});
        app_->session->openThread(app_->timeline.statusIdAt(0));
        QTRY_COMPARE(app_->eval(QStringLiteral("window.detailTop")).toString(), QStringLiteral("thread"));
        const auto threadOpen = [this] {
            return app_->eval(QStringLiteral("window.detailTop")).toString() == QLatin1String("thread");
        };
        const auto escape = [this] { QTest::keyClick(app_->window, Qt::Key_Escape); QTest::qWait(250); };

        app_->eval(QStringLiteral("mediaViewer.show([{url: '', description: '', isVideo: false}], 0, 'Bob')"));
        QVERIFY(app_->eval(QStringLiteral("mediaViewer.open")).toBool());
        escape();
        QVERIFY(!app_->eval(QStringLiteral("mediaViewer.open")).toBool());
        QVERIFY(threadOpen());

        app_->session->peek(app_->timeline.statusIdAt(1));
        QTRY_VERIFY(app_->eval(QStringLiteral("peek.opened")).toBool());
        escape();
        QVERIFY(!app_->eval(QStringLiteral("peek.opened")).toBool());
        QVERIFY(threadOpen());

        for (const QString& dialog : {QStringLiteral("shortcutsSheet"), QStringLiteral("signOutConfirm"),
                                      QStringLiteral("openLinkDialog"), QStringLiteral("palette")}) {
            app_->eval(dialog + (dialog == QLatin1String("palette") ? QStringLiteral(".openPalette()")
                                                                    : QStringLiteral(".open()")));
            QTRY_VERIFY2(app_->eval(dialog + QStringLiteral(".opened")).toBool(), qPrintable(dialog));
            QTest::qWait(150);
            escape();
            QVERIFY2(!app_->eval(dialog + QStringLiteral(".opened")).toBool(), qPrintable(dialog));
            QVERIFY2(threadOpen(), qPrintable(dialog));
        }
        escape();
        QVERIFY(!threadOpen());
    }

    void shortsHasTheKeyboardAtOnce()
    {
        start();
        QTest::keyClick(app_->window, Qt::Key_4, Qt::ControlModifier);
        app_->eval(QStringLiteral("window.showMode(4)"));
        QTest::qWait(300);
        QQuickItem* shorts = app_->ofType(QStringLiteral("ShortsMode"));
        QVERIFY(shorts != nullptr);
        const bool muted = shorts->property("muted").toBool();
        QTest::keyClick(app_->window, Qt::Key_M);
        QCOMPARE(shorts->property("muted").toBool(), !muted);
        app_->server.clearLog();
        QTest::keyClick(app_->window, Qt::Key_L);
        QTRY_VERIFY(!app_->server.requestsTo("POST", QStringLiteral("/favourite")).isEmpty());
    }

    void shortsWheelAndSwipesLandOnWholePages()
    {
        start();
        app_->eval(QStringLiteral("window.showMode(4)"));
        QTRY_VERIFY(!app_->session->shorts()->loading());
        QList<models::Status> clips;
        for (int i = 0; i < 12; ++i)
            clips.append(post(QString::number(100 + i)));
        app_->session->shorts()->model()->setStatuses(clips);

        auto* pager = app_->window->findChild<QQuickItem*>(QStringLiteral("shortsPager"));
        QVERIFY(pager != nullptr);
        QTRY_COMPARE(pager->property("count").toInt(), 12);
        const auto settled = [&](int expected) {
            QTRY_COMPARE(pager->property("currentIndex").toInt(), expected);
            QTRY_VERIFY(!pager->property("moving").toBool());
            QTRY_VERIFY(qAbs(pager->property("contentY").toReal()
                            - pager->property("originY").toReal()
                            - expected * pager->height()) < 1.0);
        };
        const auto point = pager->mapToScene(QPointF(pager->width() * 0.4,
                                                     pager->height() * 0.5)).toPoint();
        const auto scroll = [&](int angle, int pixels = 0, Qt::ScrollPhase phase = Qt::NoScrollPhase) {
            QWheelEvent event(point, app_->window->mapToGlobal(point), QPoint(0, pixels),
                              QPoint(0, angle), Qt::NoButton, Qt::NoModifier, phase, false);
            QCoreApplication::sendEvent(app_->window, &event);
            QTest::qWait(50);
        };
        const auto swipe = [&](int dy) {
            QTest::mousePress(app_->window, Qt::LeftButton, Qt::NoModifier, point);
            for (int step = 1; step <= 6; ++step)
                QTest::mouseMove(app_->window, point + QPoint(0, dy * step / 6), 30);
            QTest::mouseRelease(app_->window, Qt::LeftButton, Qt::NoModifier,
                                point + QPoint(0, dy));
            QTest::qWait(50);
        };

        settled(0);
        scroll(120);  // first-page bound
        settled(0);
        scroll(-120);
        settled(1);
        scroll(-60);
        settled(1);   // a partial high-resolution wheel tick
        scroll(-60);
        settled(2);
        scroll(120);
        settled(1);
        swipe(-30);
        settled(1);   // a short swipe must not move or leave a partial page
        swipe(-qRound(pager->height() * 0.4));
        settled(2);
        swipe(qRound(pager->height() * 0.4));
        settled(1);

        scroll(0, 0, Qt::ScrollBegin);
        scroll(0, -25, Qt::ScrollUpdate);
        settled(1);
        scroll(0, -25, Qt::ScrollUpdate);
        settled(2);
        scroll(0, -120, Qt::ScrollUpdate);
        scroll(0, -120, Qt::ScrollMomentum);
        scroll(0, 0, Qt::ScrollEnd);
        settled(2);   // one trackpad gesture, including inertia, is one page
        QTest::keyClick(app_->window, Qt::Key_Up);
        settled(1);   // pointer interactions don't break keyboard navigation
    }

    /// The bar in the window and GNOME's main menu are built from one table;
    /// with both holding a shortcut, Qt finds it ambiguous and does nothing.
    void aMenuShortcutHasOneOwner()
    {
        start();
        QSignalSpy asked(&app_->menu, &platform::MenuBar::triggered);
        for (const auto& [keys, id] : {std::pair{QKeyCombination(Qt::CTRL, Qt::Key_2), QStringLiteral("view.photos")},
                                       std::pair{QKeyCombination(Qt::CTRL, Qt::Key_1), QStringLiteral("view.home")},
                                       std::pair{QKeyCombination(Qt::CTRL, Qt::Key_F), QStringLiteral("edit.find")},
                                       std::pair{QKeyCombination(Qt::CTRL, Qt::Key_K), QStringLiteral("help.palette")}}) {
            asked.clear();
            QTest::keyClick(app_->window, keys.key(), keys.keyboardModifiers());
            QTest::qWait(50);
            QVERIFY2(asked.size() == 1, qPrintable(id + QStringLiteral(": ") + QString::number(asked.size())));
            QCOMPARE(asked.first().first().toString(), id);
        }
        QTRY_VERIFY(app_->eval(QStringLiteral("palette.opened")).toBool());
    }

    /// Window → Mini Timeline and the others have no parent: something has to
    /// hold them, or the garbage collector may take them while they are open.
    void aSecondWindowStaysOpen()
    {
        start();
        const auto open = [] {
            int n = 0;
            for (const QWindow* w : QGuiApplication::topLevelWindows()) {
                n += w->isVisible() && w->title() == QLatin1String("Mini Timeline") ? 1 : 0;
            }
            return n;
        };
        QCOMPARE(open(), 0);
        app_->eval(QStringLiteral("runAction('window.mini')"));
        QTRY_COMPARE(open(), 1);
        for (int i = 0; i < 3; ++i) {
            app_->engine->collectGarbage();
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
            QTest::qWait(20);
        }
        QCOMPARE(open(), 1);
        QCOMPARE(app_->eval(QStringLiteral("besides.length")).toInt(), 1);
        app_->eval(QStringLiteral("besides[0].close()"));
        QTRY_COMPARE(open(), 0);
        QCOMPARE(app_->eval(QStringLiteral("besides.length")).toInt(), 0);
    }

    void theAccountsComeAfterSettingsInTheirMenu()
    {
        start();
        QQuickItem* sidebar = app_->item(QStringLiteral("sidebar"));
        QMetaObject::invokeMethod(sidebar, "openAccountMenu");
        QTRY_VERIFY(app_->named(QStringLiteral("Settings…"), QAccessible::MenuItem) != nullptr);
        QTest::qWait(300);
        app_->shot(QStringLiteral("account-menu"));
        const auto y = [this](const QString& name) {
            const QQuickItem* i = app_->named(name, QAccessible::MenuItem);
            return i != nullptr ? i->mapToScene({}).y() : -1.0;
        };
        const double account = y(QStringLiteral("alice @alice@cloud.example"));
        QVERIFY(account > y(QStringLiteral("Settings…")));
        QVERIFY(account < y(QStringLiteral("Add account…")));
    }

    void longAccountIdentityCanBeRead_data()
    {
        QTest::addColumn<bool>("expired");
        QTest::addColumn<bool>("compact");
        QTest::newRow("signed-in-docked") << false << false;
        QTest::newRow("expired-docked") << true << false;
        QTest::newRow("signed-in-drawer") << false << true;
        QTest::newRow("expired-drawer") << true << true;
    }

    void longAccountIdentityCanBeRead()
    {
        QFETCH(bool, expired);
        QFETCH(bool, compact);
        const QString name = QStringLiteral("Alice with a very long example display name");
        const QString handle = QStringLiteral(
            "alice.with.a.long.username@a-very-long-example-mastodon-instance.social");
        const QString fullHandle = u'@' + handle;
        start({.signedIn = !expired, .size = compact ? QSize{480, 760} : QSize{900, 760},
               .accountDisplayName = name, .accountHandle = handle, .expiredAccount = expired});
        QQuickItem* sidebar = app_->item(QStringLiteral("sidebar"));
        QVERIFY(sidebar != nullptr);
        if (compact) {
            QQuickItem* show = app_->named(QStringLiteral("Show sidebar"), QAccessible::PushButton);
            QVERIFY(show != nullptr);
            app_->click(show);
        }
        QTRY_VERIFY(sidebar->isVisible());
        const QString screenshotId = QStringLiteral("%1-%2").arg(compact).arg(expired);
        auto* button = sidebar->findChild<QQuickItem*>(QStringLiteral("accountButton"));
        QVERIFY(button != nullptr);
        QCOMPARE(WindowApp::accessibleName(button), name + u' ' + fullHandle + QStringLiteral(", account menu"));
        auto* tip = button->findChild<QObject*>(QStringLiteral("accountIdentityToolTip"));
        QVERIFY(tip != nullptr);

        // From somewhere else: the last case may have left the pointer right
        // there, and a move to where it is already is none.
        const QPoint over = WindowApp::settledCentre(button);
        QTest::mouseMove(app_->window, QPoint(app_->window->width() - 1, 1));
        QTest::mouseMove(app_->window, over);
        QTRY_VERIFY(tip->property("opened").toBool());
        const QString tooltip = tip->property("text").toString();
        QVERIFY(tooltip.contains(name));
        QVERIFY(tooltip.contains(fullHandle));
        if (expired) {
            QVERIFY(tooltip.contains(QStringLiteral("Needs a new sign-in")));
        }
        auto* tipText = tip->property("contentItem").value<QQuickItem*>();
        QVERIFY(tipText != nullptr);
        QVERIFY(!tipText->property("truncated").toBool());
        app_->shot(QStringLiteral("account-full-tooltip-%1").arg(screenshotId));

        app_->click(button);
        QQuickItem* row = nullptr;
        QTRY_VERIFY((row = app_->named(name + u' ' + fullHandle, QAccessible::MenuItem)) != nullptr);
        QTRY_VERIFY(!tip->property("visible").toBool());
        QQuickItem* handleText = nullptr;
        bool showsExpiry = false;
        for (auto* item : WindowApp::items(row)) {
            if (item->isVisible() && item->property("text").toString() == fullHandle) {
                handleText = item;
            }
            if (item->isVisible() && item->property("text").toString() == QStringLiteral("Sign-in expired")) {
                showsExpiry = true;
            }
        }
        QVERIFY(handleText != nullptr);
        QTRY_VERIFY(handleText->property("lineCount").toInt() > 1);
        QVERIFY(!handleText->property("truncated").toBool());
        QVERIFY(handleText->property("contentWidth").toDouble() <= handleText->width() + 1);
        QVERIFY(handleText->mapToItem(row, {0, handleText->height()}).y() <= row->height() + 1);
        QCOMPARE(showsExpiry, expired);
        app_->shot(QStringLiteral("account-full-menu-%1").arg(screenshotId));
        QTest::keyClick(app_->window, Qt::Key_Escape);
        QTRY_VERIFY(app_->named(name + u' ' + fullHandle, QAccessible::MenuItem) == nullptr);
        // The same menu is available through the keyboard, without hovering.
        button->forceActiveFocus();
        QTest::keyClick(app_->window, Qt::Key_Return);
        QTRY_VERIFY(app_->named(name + u' ' + fullHandle, QAccessible::MenuItem) != nullptr);
    }

    /// The sidebar over a narrow window: a click in it is not also one on the
    /// post that lies under it.
    void aClickInTheDrawerStaysThere_data()
    {
        QTest::addColumn<QString>("name");
        QTest::newRow("a mode") << QStringLiteral("Lists");
        QTest::newRow("the account") << QStringLiteral("alice @alice@cloud.example, account menu");
    }

    void aClickInTheDrawerStaysThere()
    {
        QFETCH(QString, name);
        start({.size = {480, 760}});
        QList<models::Status> posts;
        for (int i = 0; i < 20; ++i) {
            posts.append(post(QString::number(i + 1)));
        }
        show(posts);
        QQuickItem* toggle = app_->named(QStringLiteral("Show sidebar"), QAccessible::PushButton);
        QVERIFY(toggle != nullptr);
        app_->click(toggle);
        QTRY_VERIFY(app_->item(QStringLiteral("sidebar"))->isVisible());
        QQuickItem* inside = app_->named(name);
        QVERIFY(inside != nullptr);
        app_->click(inside);
        QTest::qWait(100);
        QVERIFY(app_->thread.focusedStatusId().isEmpty());
    }

    /// The first screen: what this is, and three ways to start.
    void theFirstScreenOffersThreeWaysToStart()
    {
        QFile file(QStringLiteral(":/test-data/directory-vectors.json"));
        QVERIFY2(file.open(QIODevice::ReadOnly), qPrintable(file.errorString()));
        const QJsonObject vectors = QJsonDocument::fromJson(file.readAll()).object();
        const auto vector = [&vectors](const char* name) {
            return vectors.value(QLatin1String(name)).toString().toUtf8();
        };
        start({.signedIn = false, .size = {900, 760}});
        for (const char* name : {"keys", "servers"}) {
            app_->server.setAnswer("GET", QStringLiteral("/lists/%1.json").arg(QLatin1String(name)),
                                   QJsonDocument::fromJson(vector(name)).object(),
                                   network::testing::MockServer::Access::Public);
        }
        network::ServerDirectory* directory = app_->session->serverFinder()->directory();
        directory->setSource(QUrl(QStringLiteral("https://cloud.example/lists/")),
                             {{QStringLiteral("root"),
                               QByteArray::fromBase64(vector("root"), QByteArray::Base64UrlEncoding)}});
        directory->setClock([] {
            return QDateTime::fromString(QStringLiteral("2026-12-20T00:00:00Z"), Qt::ISODate);
        });
        QTest::qWait(100);
        app_->shot(QStringLiteral("welcome"));
        QVERIFY(app_->named(QStringLiteral("A calmer and better social network")) != nullptr);
        QVERIFY(app_->named(QStringLiteral("Run your own server")) != nullptr);
        QVERIFY(app_->named(QStringLiteral("Your server")) == nullptr);

        // An account that exists: the field, ready to type in.
        app_->click(app_->named(QStringLiteral("I have an account")));
        QTRY_VERIFY(app_->named(QStringLiteral("Your server")) != nullptr);
        QTest::qWait(50);
        const QString compatibility = QStringLiteral(
            "Works with Aloha Social (via Nextcloud) and other Fediverse servers with a compatible Mastodon API.");
        QQuickItem* compatibilityText = nullptr;
        for (QQuickItem* item : WindowApp::items(app_->window->contentItem())) {
            if (item->isVisible() && item->property("text").toString() == compatibility) {
                compatibilityText = item;
                break;
            }
        }
        QVERIFY(compatibilityText != nullptr);
        QVERIFY(compatibilityText->height() > 0);
        app_->shot(QStringLiteral("welcome-sign-in"));
        QVERIFY(app_->named(QStringLiteral("Your server"))->hasActiveFocus());
        app_->click(app_->named(QStringLiteral("Back")));

        // None yet: the servers, and one of them in full.
        app_->click(app_->named(QStringLiteral("Find a server with free accounts")));
        QTRY_VERIFY(app_->named(QStringLiteral("Example Social")) != nullptr);
        QTest::qWait(50);
        app_->shot(QStringLiteral("welcome-servers"));
        app_->click(app_->named(QStringLiteral("Example Social")));
        QTRY_VERIFY(app_->named(QStringLiteral("Country: Germany")) != nullptr);
        QTest::qWait(300);
        app_->shot(QStringLiteral("welcome-server"));
        QVERIFY(app_->named(QStringLiteral("1. Be kind.")) != nullptr);
        app_->click(app_->named(QStringLiteral("Back")));
        QTRY_VERIFY(app_->named(QStringLiteral("small.example")) != nullptr);
        app_->click(app_->named(QStringLiteral("Back")));
        QTRY_VERIFY(app_->named(QStringLiteral("I have an account")) != nullptr);
    }

    void beforeSignInThereIsNothingToOpen()
    {
        start({.signedIn = false});
        for (const char* id : {"file.newWindow", "window.mini", "view.catchUp", "view.home", "edit.find",
                               "file.newPost", "post.open"}) {
            QVERIFY2(!app_->menu.isEnabled(QString::fromLatin1(id)), id);
        }
        for (const char* id : {"account.add", "app.settings", "help.shortcuts", "app.about", "help.issue"}) {
            QVERIFY2(app_->menu.isEnabled(QString::fromLatin1(id)), id);
        }
        start();
        for (const char* id : {"file.newWindow", "window.mini", "view.catchUp", "view.home", "edit.find"}) {
            QVERIFY2(app_->menu.isEnabled(QString::fromLatin1(id)), id);
        }
    }

    /// A list that could not be loaded says so, with a way to try again.
    void aListThatFailedIsNotAnEmptyOne()
    {
        start();
        const QString again = QStringLiteral("Try again");
        app_->server.setOffline(true);
        for (const auto& [open, close] : {std::pair{"showMode(sidebar.listsMode); app.lists.refresh()", ""},
                                          std::pair{"app.saved.showBookmarks()", "app.saved.close()"},
                                          std::pair{"app.openProfile('5')", "app.profile.close()"},
                                          std::pair{"app.openThread('no-such-post')", "app.closeThread()"},
                                          std::pair{"app.openThread(posts.statusIdAt(2))", "app.closeThread()"}}) {
            app_->server.setOffline(true);
            app_->eval(QString::fromLatin1(open));
            QTRY_VERIFY2(app_->named(again, QAccessible::Button) != nullptr, open);
            QTest::qWait(50);
            if (open == QLatin1String("app.openProfile('5')")) {
                app_->shot(QStringLiteral("profile-failed"));
            }
            app_->server.setOffline(false);
            QQuickItem* button = app_->named(again, QAccessible::Button);
            QVERIFY2(button != nullptr && WindowApp::uncovered(button), open);
            app_->click(button);
            if (open != QLatin1String("app.openThread('no-such-post')")) {
                QTRY_VERIFY2(app_->named(again, QAccessible::Button) == nullptr, open);
            }
            app_->eval(QString::fromLatin1(close));
        }

        app_->server.setOffline(true);
        app_->eval(QStringLiteral("collectionsWindow.open()"));
        auto* window = qobject_cast<QQuickWindow*>(app_->object(QStringLiteral("collectionsWindow")));
        QVERIFY(window != nullptr);
        QTRY_VERIFY(app_->named(again, QAccessible::Button, window) != nullptr);
        QVERIFY(app_->named(QStringLiteral("New Collection…"), QAccessible::Button, window) != nullptr);
        window->close();
    }

    /// Asked first: these cannot be taken back.
    void whatCannotBeUndoneIsAskedFirst()
    {
        start();
        app_->session->requestDetachQuote(QStringLiteral("7"), QStringLiteral("8"));
        QTRY_VERIFY(app_->named(QStringLiteral("Remove"), QAccessible::Button) != nullptr);
        QTest::qWait(300);
        app_->shot(QStringLiteral("confirm"));
        const auto asked = [this](const char* method) {
            return app_->server.requestsTo(method, QStringLiteral("/revoke")).size();
        };
        QTest::keyClick(app_->window, Qt::Key_Escape);
        QTRY_VERIFY(app_->named(QStringLiteral("Remove"), QAccessible::Button) == nullptr);
        QCOMPARE(asked("POST"), 0);
        app_->session->requestDetachQuote(QStringLiteral("7"), QStringLiteral("8"));
        QTRY_VERIFY(app_->named(QStringLiteral("Remove"), QAccessible::Button) != nullptr);
        QTest::qWait(300);
        app_->click(app_->named(QStringLiteral("Remove"), QAccessible::Button));
        QTRY_COMPARE(asked("POST"), 1);

        // Blocking a whole server, in Settings.
        app_->eval(QStringLiteral("settingsWindow.openPage('safety')"));
        auto* settings = qobject_cast<QQuickWindow*>(app_->object(QStringLiteral("settingsWindow")));
        QVERIFY(settings != nullptr);
        QTRY_VERIFY(app_->named(QStringLiteral("example.social"), QAccessible::EditableText, settings) != nullptr);
        app_->named(QStringLiteral("example.social"), QAccessible::EditableText, settings)
            ->setProperty("text", QStringLiteral("bad.example"));
        QQuickItem* block = app_->named(QStringLiteral("Block server"), QAccessible::Button, settings);
        QVERIFY(block != nullptr);
        QMetaObject::invokeMethod(block, "clicked");
        QTRY_VERIFY(app_->named(QStringLiteral("Cancel"), QAccessible::Button, settings) != nullptr);
        QTest::qWait(100);
        QVERIFY(app_->server.requestsTo("POST", QStringLiteral("domain_blocks")).isEmpty());
        settings->close();
    }

    void showingNumbersInAppearanceRecoversTheVisiblePostWithoutReloading()
    {
        start({.size = {1280, 760}, .nextcloud = true}, [](network::testing::MockServer& server) {
            server.setSocial(QStringLiteral("counts"), QJsonObject{{QStringLiteral("hide"), true}});
        });
        const auto findRow = [this](const QString& wanted = {}) -> QQuickItem* {
            for (auto* item : WindowApp::items(app_->window->contentItem())) {
                if (!item->isVisible() || !WindowApp::isType(item, QStringLiteral("StatusRow"))) continue;
                const QString id = item->property("statusId").toString();
                if ((!wanted.isEmpty() && id == wanted) || (wanted.isEmpty() && id.toInt() % 11 != 0)) return item;
            }
            return nullptr;
        };
        QTRY_VERIFY(findRow() != nullptr);
        const QString id = findRow()->property("statusId").toString();
        QVERIFY(!id.isEmpty());
        QVERIFY(findRow(id)->property("favouritesCount").toString().isEmpty());
        const qsizetype homes = app_->server.requestsTo("GET", QStringLiteral("/api/v1/timelines/home")).size();
        app_->server.setSilent(QStringLiteral("/api/v1/statuses/"));
        app_->eval(QStringLiteral("settingsWindow.openPage('appearance')"));
        auto* settings = qobject_cast<QQuickWindow*>(app_->object(QStringLiteral("settingsWindow")));
        QVERIFY(settings != nullptr);
        QVERIFY(QTest::qWaitForWindowExposed(settings));
        settings->requestActivate();
        QTRY_VERIFY(settings->isActive());
        QQuickItem* toggle = nullptr;
        QTRY_VERIFY((toggle = app_->named(QStringLiteral("Show the numbers"), QAccessible::CheckBox, settings)) != nullptr);
        QVERIFY(!toggle->property("checked").toBool());
        toggle->forceActiveFocus();
        QTest::keyClick(settings, Qt::Key_Space);
        QTRY_VERIFY(toggle->property("checked").toBool());
        QTRY_COMPARE(app_->server.requestsTo("PATCH", QStringLiteral("/api/v1/social/counts")).size(), 1);
        settings->close();
        QVERIFY(findRow(id) && !findRow(id)->property("countsReady").toBool());
        app_->server.setSilent({});
        QTRY_VERIFY(findRow(id) && findRow(id)->property("countsReady").toBool());
        QCOMPARE(findRow(id)->property("favouritesCount").toString(), QString::number(id.toInt() % 11));
        QCOMPARE(app_->server.requestsTo("GET", QStringLiteral("/api/v1/timelines/home")).size(), homes);
    }

    void theSettingsSectionsAreAList()
    {
        start();
        app_->eval(QStringLiteral("settingsWindow.open()"));
        auto* settings = qobject_cast<QQuickWindow*>(app_->object(QStringLiteral("settingsWindow")));
        QVERIFY(settings != nullptr);
        QVERIFY(QTest::qWaitForWindowExposed(settings));
        settings->requestActivate();
        QTRY_VERIFY(settings->isActive());
        for (int i = 0; i < 12; ++i) {
            const QStringList names = goRound(settings);
            QVERIFY(!names.isEmpty());
            QQuickItem* on = app_->named(QStringLiteral("Search settings"), QAccessible::EditableText, settings);
            QVERIFY(on != nullptr);
            on->forceActiveFocus();
            QTest::keyClick(settings, Qt::Key_Down);   // into the sections
            if (i == 1) {
                app_->shot(QStringLiteral("settings-ring"));
            }
            QTest::keyClick(settings, Qt::Key_Down);   // the next one
            QTest::qWait(50);
        }
        settings->close();
    }

    void everySettingsPageCanReachItsLastRow()
    {
        start();
        app_->eval(QStringLiteral("settingsWindow.open()"));
        auto* settings = qobject_cast<QQuickWindow*>(app_->object(QStringLiteral("settingsWindow")));
        QVERIFY(settings != nullptr);
        settings->resize(460, 420);
        QVERIFY(QTest::qWaitForWindowExposed(settings));
        settings->requestActivate();
        QTRY_VERIFY(settings->isActive());

        const auto visiblePage = [&]() -> QQuickItem* {
            for (QQuickItem* item : WindowApp::items(settings->contentItem())) {
                if (item->objectName() == QLatin1String("settingsPage") && item->isVisible()) {
                    return item;
                }
            }
            return nullptr;
        };
        const auto scrollArea = [](QQuickItem* page) {
            return page->property("contentItem").value<QQuickItem*>();
        };
        for (const char* name : {"accounts", "appearance", "reading", "posting", "feeds", "sync",
                                 "notifications", "desktop", "server", "filters", "safety",
                                 "nextcloud", "privacy", "storage", "about"}) {
            app_->eval(QStringLiteral("settingsWindow.openPage('%1')").arg(QLatin1String(name)));
            QTRY_VERIFY(visiblePage() != nullptr);
            QQuickItem* page = visiblePage();
            QQuickItem* flick = scrollArea(page);
            QVERIFY(flick != nullptr);
            QQuickItem* content = nullptr;
            for (QQuickItem* item : WindowApp::items(page)) {
                if (item->objectName() == QLatin1String("settingsPageContent")) {
                    content = item;
                    break;
                }
            }
            QVERIFY(content != nullptr);
            const auto lastRowVisible = [&] {
                const qreal origin = flick->property("originY").toReal();
                const qreal end = std::max(origin, origin + flick->property("contentHeight").toReal()
                                                      - flick->height());
                flick->setProperty("contentY", end);
                return content->height() > 0
                    && content->mapRectToItem(flick, content->boundingRect()).bottom()
                        <= flick->height() - 15;
            };
            // The 16px bottom margin must remain even on pages with more
            // rows than fit in the viewport, including server capabilities.
            QTRY_VERIFY2(lastRowVisible(), name);
        }

        app_->eval(QStringLiteral("settingsWindow.openPage('appearance')"));
        QTRY_VERIFY(visiblePage() != nullptr);
        QQuickItem* flick = scrollArea(visiblePage());
        QVERIFY(flick != nullptr);
        QQuickItem* playSounds = app_->named(QStringLiteral("Play sounds"), QAccessible::CheckBox, settings);
        QQuickItem* autoAdvance = app_->named(QStringLiteral("Play the next short when one ends"),
                                             QAccessible::CheckBox, settings);
        QVERIFY(playSounds != nullptr);
        QVERIFY(autoAdvance != nullptr);
        flick->setProperty("contentY", flick->property("originY"));
        playSounds->forceActiveFocus(Qt::TabFocusReason);
        QTest::keyClick(settings, Qt::Key_Tab);
        QTRY_VERIFY(autoAdvance->hasActiveFocus());
        QTRY_VERIFY(autoAdvance->mapRectToItem(flick, autoAdvance->boundingRect()).bottom()
                    <= flick->height());
        auto* label = autoAdvance->property("contentItem").value<QQuickItem*>();
        QVERIFY(label != nullptr);
        QVERIFY(!label->property("truncated").toBool());
        app_->shot(QStringLiteral("settings-appearance-bottom"));

        // Focus is a local overlay, and this new accessible checkbox uses
        // the very same state as the account and tray menu actions.
        QQuickItem* focus = app_->named(QStringLiteral("Focus mode (reduce distractions)"),
                                       QAccessible::CheckBox, settings);
        QVERIFY(focus != nullptr);
        focus->forceActiveFocus(Qt::TabFocusReason);
        QTest::keyClick(settings, Qt::Key_Space);
        QTRY_VERIFY(app_->desktop->focusMode());
        QTest::keyClick(settings, Qt::Key_Space);
        QTRY_VERIFY(!app_->desktop->focusMode());
        settings->close();
    }

    // ---- 12 §3 — a screen reader -------------------------------------------

    void keyboardNavigationAtLargeTextScale_data()
    {
        QTest::addColumn<int>("width");
        QTest::addColumn<QString>("scheme");
        QTest::newRow("wide-light") << 1180 << QStringLiteral("light");
        QTest::newRow("wide-dark") << 1180 << QStringLiteral("dark");
        QTest::newRow("compact-light") << 480 << QStringLiteral("light");
        QTest::newRow("compact-dark") << 480 << QStringLiteral("dark");
    }

    void keyboardNavigationAtLargeTextScale()
    {
        QFETCH(int, width);
        QFETCH(QString, scheme);
        start({.size = {width, 820}});
        auto* settings = app_->session->settings();
        settings->setColourScheme(scheme);
        settings->setThemeVariant(QStringLiteral("highContrast"));
        settings->setTextScale(2.0);
        settings->setReduceMotion(true);
        QCOMPARE(settings->textScale(), 2.0);
        QCOMPARE(settings->themeVariant(), QStringLiteral("highContrast"));
        QVERIFY(settings->reduceMotion());

        QQuickItem* sidebar = app_->item(QStringLiteral("sidebar"));
        QVERIFY(sidebar != nullptr);
        const auto openSidebar = [&] {
            if (!sidebar->isVisible()) {
                QQuickItem* toggle = app_->named(QStringLiteral("Show sidebar"), QAccessible::PushButton);
                QVERIFY(toggle != nullptr);
                toggle->forceActiveFocus(Qt::TabFocusReason);
                QTest::keyClick(app_->window, Qt::Key_Space);
                QTRY_VERIFY(sidebar->isVisible());
            }
        };
        openSidebar();
        QQuickItem* home = app_->named(QStringLiteral("My Feed"), QAccessible::Button);
        QQuickItem* photos = app_->named(QStringLiteral("Photos"), QAccessible::Button);
        QVERIFY(home != nullptr);
        QVERIFY(photos != nullptr);
        home->forceActiveFocus(Qt::TabFocusReason);
        QTest::keyClick(app_->window, Qt::Key_Down);
        QCOMPARE(app_->window->activeFocusItem(), photos);
        QTest::keyClick(app_->window, Qt::Key_Up);
        QCOMPARE(app_->window->activeFocusItem(), home);
        QTest::keyClick(app_->window, Qt::Key_Down);
        QTRY_VERIFY(WindowApp::uncovered(photos));
        QTest::keyClick(app_->window, Qt::Key_Return);
        QTRY_COMPARE(sidebar->property("currentMode").toInt(), 2);

        openSidebar();
        home = app_->named(QStringLiteral("My Feed"), QAccessible::Button);
        QVERIFY(home != nullptr);
        auto* accessible = QAccessible::queryAccessibleInterface(home);
        QVERIFY(accessible != nullptr);
        QCOMPARE(accessible->text(QAccessible::Name), QStringLiteral("My Feed"));
        auto* action = accessible->actionInterface();
        QVERIFY(action != nullptr);
        QVERIFY(action->actionNames().contains(QAccessibleActionInterface::pressAction()));
        action->doAction(QAccessibleActionInterface::pressAction());
        QTRY_COMPARE(sidebar->property("currentMode").toInt(), 0);
    }

    void mediaAltNamesAreNeverBlank()
    {
        start();
        models::Status s = post(QStringLiteral("1"));
        models::MediaAttachment described;
        described.id = QStringLiteral("m1");
        described.kind = models::AttachmentKind::Image;
        described.url = QUrl(QStringLiteral("https://cloud.example/one.jpg"));
        described.description = QStringLiteral("A red kite in flight");
        models::MediaAttachment empty = described;
        empty.id = QStringLiteral("m2");
        empty.url = QUrl(QStringLiteral("https://cloud.example/two.jpg"));
        empty.description.clear();
        models::MediaAttachment whitespace = empty;
        whitespace.id = QStringLiteral("m3");
        whitespace.url = QUrl(QStringLiteral("https://cloud.example/three.jpg"));
        whitespace.description = QStringLiteral("  \t\n  ");
        s.attachments = {described, empty, whitespace};
        show({s});
        QTRY_VERIFY(app_->named(QStringLiteral("A red kite in flight"), QAccessible::Graphic) != nullptr);
        const auto undescribed = [&] {
            int count = 0;
            for (QQuickItem* item : WindowApp::items(app_->window->contentItem())) {
                if (item->isVisible() && WindowApp::accessibleRole(item) == QAccessible::Graphic
                    && WindowApp::accessibleName(item) == QStringLiteral("Media without a description")) {
                    ++count;
                }
            }
            return count;
        };
        // Both absent and whitespace-only descriptions must be announced as
        // missing, rather than producing a blank screen-reader name or ALT badge.
        QTRY_COMPARE(undescribed(), 2);
    }

    void whatHappensIsAnnounced()
    {
        static QStringList said;
        said.clear();
        QAccessible::installUpdateHandler([](QAccessibleEvent* e) {
            if (e->type() == QAccessible::Announcement) {
                said.append(static_cast<QAccessibleAnnouncementEvent*>(e)->message());
            }
        });
        start();
        app_->session->toast(QStringLiteral("Link copied"));
        QTRY_VERIFY(said.contains(QStringLiteral("Link copied")));
        QTRY_VERIFY(app_->named(QStringLiteral("Link copied"), QAccessible::AlertMessage) != nullptr);
        app_->server.setOffline(true);
        app_->session->refresh();
        QTRY_VERIFY(said.contains(QStringLiteral("Offline — showing what's cached")));
        QAccessible::installUpdateHandler(nullptr);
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

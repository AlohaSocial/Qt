// SPDX-License-Identifier: GPL-3.0-or-later
// The buttons on a Linux notification, against a private dbus-daemon and a
// stand-in for the notification service. Builds on macOS too, and is skipped
// where no dbus-daemon is installed.

#include "aloha/platform/NotificationService.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVirtualObject>
#include <QMutex>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QThread>
#include <QtTest>

#include <optional>

namespace aloha::platform {
std::unique_ptr<NotificationService> createFreedesktopNotificationService(TrayService*);
}

using namespace aloha::platform;

namespace {

const QString kNotifications = QStringLiteral("org.freedesktop.Notifications");

class FakeDaemon : public QDBusVirtualObject {
public:
    mutable QMutex mutex;
    QList<QVariantList> notified;
    QStringList capabilities;

    QString introspect(const QString&) const override { return {}; }
    bool handleMessage(const QDBusMessage& msg, const QDBusConnection& conn) override
    {
        const QMutexLocker lock(&mutex);
        if (msg.member() == QLatin1String("GetCapabilities")) {
            conn.send(msg.createReply(QVariant(capabilities)));
        } else if (msg.member() == QLatin1String("Notify")) {
            notified << msg.arguments();
            conn.send(msg.createReply(QVariant(uint(42))));
        } else {
            return false;
        }
        return true;
    }
};

DesktopNotification mention()
{
    DesktopNotification n;
    n.key = QStringLiteral("k");
    n.title = QStringLiteral("Mia mentioned you");
    n.target = QStringLiteral("status:7");
    n.payload = QStringLiteral("{\"status\":\"7\"}");
    n.actions = {{QStringLiteral("reply"), QStringLiteral("Reply"), true,
                  QStringLiteral("Write a reply"), QStringLiteral("Send")},
                 {QStringLiteral("favourite"), QStringLiteral("Favorite"), false, {}, {}}};
    return n;
}

}  // namespace

class NotificationActionsTest : public QObject {
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        const QString exe = QStandardPaths::findExecutable(QStringLiteral("dbus-daemon"));
        if (exe.isEmpty()) {
            QSKIP("dbus-daemon is not installed");
        }
        QFile config(dir_.filePath(QStringLiteral("bus.conf")));
        QVERIFY(config.open(QIODevice::WriteOnly));
        config.write("<busconfig><type>session</type><listen>unix:tmpdir=/tmp</listen>"
                     "<auth>EXTERNAL</auth><policy context=\"default\">"
                     "<allow send_destination=\"*\" eavesdrop=\"true\"/>"
                     "<allow eavesdrop=\"true\"/><allow own=\"*\"/></policy></busconfig>");
        config.close();
        bus_.start(exe, {QStringLiteral("--config-file=") + config.fileName(),
                         QStringLiteral("--nofork"), QStringLiteral("--print-address=1")});
        QVERIFY(bus_.waitForStarted());
        QVERIFY(bus_.waitForReadyRead(10000));
        const QByteArray address = bus_.readLine().trimmed();
        // Before anything asks for the session bus: never the person's own.
        qputenv("DBUS_SESSION_BUS_ADDRESS", address);
        desktop_ = QDBusConnection::connectToBus(QString::fromUtf8(address),
                                                 QStringLiteral("desktop"));
        QVERIFY(desktop_->registerService(kNotifications));
        fake_ = new FakeDaemon;
        QVERIFY(desktop_->registerVirtualObject(QStringLiteral("/org/freedesktop/Notifications"),
                                                fake_));
        fake_->moveToThread(&worker_);
        worker_.start();
    }

    void cleanupTestCase()
    {
        if (desktop_) {
            desktop_->unregisterObject(QStringLiteral("/org/freedesktop/Notifications"));
            QDBusConnection::disconnectFromBus(QStringLiteral("desktop"));
        }
        worker_.quit();
        worker_.wait();
        delete fake_;
        bus_.kill();
        bus_.waitForFinished();
    }

    void aReplyIsTypedWhereTheDesktopOffersIt()
    {
        const auto service = shown({QStringLiteral("actions"), QStringLiteral("inline-reply")});
        {
            const QMutexLocker lock(&fake_->mutex);
            QCOMPARE(fake_->notified.at(0).at(5).toStringList(),
                     (QStringList{QStringLiteral("default"), QStringLiteral("Open"),
                                  QStringLiteral("inline-reply"), QStringLiteral("Reply"),
                                  QStringLiteral("favourite"), QStringLiteral("Favorite")}));
            const auto hints = qdbus_cast<QVariantMap>(fake_->notified.at(0).at(6));
            QCOMPARE(hints.value(QStringLiteral("x-kde-reply-placeholder-text")).toString(),
                     QStringLiteral("Write a reply"));
            QCOMPARE(hints.value(QStringLiteral("x-kde-reply-submit-button-text")).toString(),
                     QStringLiteral("Send"));
        }
        QSignalSpy pressed(service.get(), &NotificationService::actionTriggered);
        QSignalSpy activated(service.get(), &NotificationService::activated);
        say(QStringLiteral("NotificationReplied"), 42, QStringLiteral("Hello Mia"));
        QTRY_COMPARE(pressed.count(), 1);
        QCOMPARE(pressed.at(0), (QVariantList{QStringLiteral("reply"), mention().payload,
                                              QStringLiteral("Hello Mia")}));
        say(QStringLiteral("ActionInvoked"), 42, QStringLiteral("favourite"));
        QTRY_COMPARE(pressed.count(), 2);
        QCOMPARE(pressed.at(1).at(0).toString(), QStringLiteral("favourite"));
        QCOMPARE(activated.count(), 0);
        // The signals go to every app: another one's notification is not ours.
        say(QStringLiteral("ActionInvoked"), 43, QStringLiteral("favourite"));
        say(QStringLiteral("ActionInvoked"), 42, QStringLiteral("default"));
        QTRY_COMPARE(activated.count(), 1);
        QCOMPARE(pressed.count(), 2);
    }

    void replyComesBackEmptyWhereNothingCanBeTyped()
    {
        const auto service = shown({QStringLiteral("actions")});
        {
            const QMutexLocker lock(&fake_->mutex);
            QCOMPARE(fake_->notified.at(0).at(5).toStringList().at(2), QStringLiteral("reply"));
        }
        QSignalSpy pressed(service.get(), &NotificationService::actionTriggered);
        say(QStringLiteral("ActionInvoked"), 42, QStringLiteral("reply"));
        QTRY_COMPARE(pressed.count(), 1);
        QCOMPARE(pressed.at(0).at(0).toString(), QStringLiteral("reply"));
        QVERIFY(pressed.at(0).at(2).toString().isEmpty());
    }

    void noButtonsWhereTheDesktopHasNone()
    {
        const auto service = shown({QStringLiteral("body")});
        const QMutexLocker lock(&fake_->mutex);
        QVERIFY(fake_->notified.at(0).at(5).toStringList().isEmpty());
    }

private:
    /// A service with the mention posted, on a desktop that can do this much.
    std::unique_ptr<NotificationService> shown(const QStringList& capabilities)
    {
        {
            const QMutexLocker lock(&fake_->mutex);
            fake_->capabilities = capabilities;
            fake_->notified.clear();
        }
        auto service = createFreedesktopNotificationService(nullptr);
        service->post(mention());
        const auto count = [this] {
            const QMutexLocker lock(&fake_->mutex);
            return fake_->notified.size();
        };
        [&] { QTRY_COMPARE(count(), 1); }();
        QTest::qWait(50);   // the answer with its number
        return service;
    }

    void say(const QString& name, uint id, const QString& text)
    {
        QDBusMessage signal = QDBusMessage::createSignal(
            QStringLiteral("/org/freedesktop/Notifications"), kNotifications, name);
        signal << id << text;
        desktop_->send(signal);
    }

    QTemporaryDir dir_;
    QProcess bus_;
    QThread worker_;
    std::optional<QDBusConnection> desktop_;
    FakeDaemon* fake_ = nullptr;
};

QTEST_GUILESS_MAIN(NotificationActionsTest)
#include "tst_NotificationActions.moc"

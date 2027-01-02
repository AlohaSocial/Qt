// SPDX-License-Identifier: GPL-3.0-or-later
// What the app says to a Linux desktop over the session bus, against a
// private dbus-daemon and a small stand-in for the desktop: notifications,
// the GlobalShortcuts and Background portals, and the media controls. It
// builds on macOS too and is skipped where no dbus-daemon is installed.

#include "PortalAutostart.h"
#include "PortalGlobalShortcut.h"
#include "PortalCredentialStore.h"
#include <QDBusUnixFileDescriptor>
#include <unistd.h>

#include "aloha/platform/NotificationService.h"
#include "aloha/platform/NowPlayingService.h"
#include "aloha/platform/SingleInstance.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCall>
#include <QDBusVariant>
#include <QDBusVirtualObject>
#include <QMutex>
#include <QProcess>
#include <QScopeGuard>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QThread>
#include <QtTest>

namespace aloha::platform {
std::unique_ptr<NotificationService> createFreedesktopNotificationService(TrayService*);
std::unique_ptr<NotificationService> createPortalNotificationService();
}

using namespace aloha::platform;

namespace {

const QString kNotifications = QStringLiteral("org.freedesktop.Notifications");
const QString kPortal = QStringLiteral("org.freedesktop.portal.Desktop");
const QString kPortalPath = QStringLiteral("/org/freedesktop/portal/desktop");

struct Shortcut {
    QString id;
    QVariantMap properties;
};

QDBusArgument& operator<<(QDBusArgument& arg, const Shortcut& s)
{
    arg.beginStructure();
    arg << s.id << s.properties;
    arg.endStructure();
    return arg;
}

const QDBusArgument& operator>>(const QDBusArgument& arg, Shortcut& s)
{
    arg.beginStructure();
    arg >> s.id >> s.properties;
    arg.endStructure();
    return arg;
}

}  // namespace

Q_DECLARE_METATYPE(Shortcut)

namespace {

/// The notification daemon and the portal, as far as the app uses them.
class FakeDesktop : public QDBusVirtualObject {
public:
    mutable QMutex mutex;
    QList<QVariantList> notified;
    QList<QVariantList> portalNotifications;
    QVariantMap secretOptions;
    QByteArray portalSecret = QByteArray("fake-only-app-master-secret-for-test");
    bool denyNotifications = false;
    QStringList calls;
    QVariantMap background;
    /// What the person answers: 0 yes, 1 no.
    uint answer = 0;
    bool offersShortcuts = true;

    QString introspect(const QString&) const override { return {}; }

    bool handleMessage(const QDBusMessage& msg, const QDBusConnection& conn) override
    {
        const QMutexLocker lock(&mutex);
        const QString member = msg.member();
        const QVariantList args = msg.arguments();
        calls << member;
        if (member == QLatin1String("GetCapabilities")) {
            conn.send(msg.createReply(QVariant(QStringList{
                QStringLiteral("actions"), QStringLiteral("body"), QStringLiteral("body-markup")})));
        } else if (member == QLatin1String("Notify")) {
            notified << args;
            conn.send(msg.createReply(QVariant(uint(41 + notified.size()))));
        } else if (member == QLatin1String("AddNotification")) {
            portalNotifications << args;
            if (denyNotifications) {
                conn.send(msg.createErrorReply(QDBusError::AccessDenied, QStringLiteral("denied")));
            } else {
                conn.send(msg.createReply());
            }
        } else if (member == QLatin1String("RemoveNotification")) {
            conn.send(msg.createReply());
        } else if (member == QLatin1String("RetrieveSecret")) {
            secretOptions = qdbus_cast<QVariantMap>(args.value(1));
            const auto fd = qvariant_cast<QDBusUnixFileDescriptor>(args.value(0));
            if (answer == 0 && (!fd.isValid() || write(fd.fileDescriptor(), portalSecret.constData(),
                    static_cast<size_t>(portalSecret.size())) != portalSecret.size())) {
                conn.send(msg.createErrorReply(QDBusError::Failed, QStringLiteral("descriptor write failed")));
            } else {
                respond(msg, conn, secretOptions, {{QStringLiteral("token"), QStringLiteral("test-portal-token")}});
            }
        } else if (member == QLatin1String("CloseNotification") || member == QLatin1String("Close")) {
            conn.send(msg.createReply());
        } else if (member == QLatin1String("Get")) {
            if (!offersShortcuts && args.value(0).toString().endsWith(QLatin1String("GlobalShortcuts"))) {
                conn.send(msg.createErrorReply(QDBusError::InvalidArgs, QStringLiteral("no such interface")));
            } else {
                conn.send(msg.createReply(QVariant::fromValue(QDBusVariant(uint(1)))));
            }
        } else if (member == QLatin1String("CreateSession")) {
            const auto options = qdbus_cast<QVariantMap>(args.value(0));
            respond(msg, conn, options,
                    {{QStringLiteral("session_handle"), session()}});
        } else if (member == QLatin1String("BindShortcuts")) {
            const auto shortcuts = qdbus_cast<QList<Shortcut>>(args.value(1));
            QList<Shortcut> bound;
            for (Shortcut s : shortcuts) {
                s.properties = {{QStringLiteral("trigger_description"), QStringLiteral("Super+N")}};
                bound << s;
            }
            respond(msg, conn, qdbus_cast<QVariantMap>(args.value(3)),
                    {{QStringLiteral("shortcuts"), QVariant::fromValue(bound)}});
        } else if (member == QLatin1String("RequestBackground")) {
            background = qdbus_cast<QVariantMap>(args.value(1));
            const bool on = answer == 0 && background.value(QStringLiteral("autostart")).toBool();
            respond(msg, conn, background,
                    {{QStringLiteral("background"), answer == 0}, {QStringLiteral("autostart"), on}});
        } else {
            return false;
        }
        return true;
    }

    static QString session() { return QStringLiteral("/org/freedesktop/portal/desktop/session/x/1"); }

private:
    void respond(const QDBusMessage& msg, const QDBusConnection& conn, const QVariantMap& options,
                 const QVariantMap& results) const
    {
        QString sender = msg.service().mid(1);
        sender.replace(u'.', u'_');
        const QString path = QStringLiteral("/org/freedesktop/portal/desktop/request/%1/%2")
                                 .arg(sender, options.value(QStringLiteral("handle_token")).toString());
        conn.send(msg.createReply(QVariant::fromValue(QDBusObjectPath(path))));
        QDBusMessage response = QDBusMessage::createSignal(
            path, QStringLiteral("org.freedesktop.portal.Request"), QStringLiteral("Response"));
        response << answer << results;
        conn.send(response);
    }
};

}  // namespace

class LinuxDesktopTest : public QObject {
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("AlohaTests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_LinuxDesktop"));
        qDBusRegisterMetaType<Shortcut>();
        qDBusRegisterMetaType<QList<Shortcut>>();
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
        daemon_.start(exe, {QStringLiteral("--config-file=") + config.fileName(),
                            QStringLiteral("--nofork"), QStringLiteral("--print-address=1")});
        QVERIFY(daemon_.waitForStarted());
        QVERIFY(daemon_.waitForReadyRead(10000));
        const QByteArray address = daemon_.readLine().trimmed();
        QVERIFY(!address.isEmpty());
        // Before anything asks for the session bus: the code under test then
        // finds this one, never the person's.
        qputenv("DBUS_SESSION_BUS_ADDRESS", address);
        QVERIFY2(QDBusConnection::sessionBus().isConnected(), qPrintable(QString::fromUtf8(address) + u' ' + QDBusConnection::sessionBus().lastError().message()));

        desktopBus_ = QDBusConnection::connectToBus(QString::fromUtf8(address), QStringLiteral("desktop"));
        QVERIFY(desktopBus_->registerService(kNotifications));
        QVERIFY(desktopBus_->registerService(kPortal));
        fake_ = new FakeDesktop;
        QVERIFY(desktopBus_->registerVirtualObject(QStringLiteral("/org/freedesktop"), fake_,
                                                   QDBusConnection::SubPath));
        fake_->moveToThread(&worker_);
        worker_.start();
    }

    void cleanupTestCase()
    {
        if (desktopBus_) {
            desktopBus_->unregisterObject(QStringLiteral("/org/freedesktop"),
                                          QDBusConnection::UnregisterTree);
            QDBusConnection::disconnectFromBus(QStringLiteral("desktop"));
        }
        worker_.quit();
        worker_.wait();
        delete fake_;
        daemon_.kill();
        daemon_.waitForFinished();
    }

    void init()
    {
        QSettings().clear();
        qunsetenv("XDG_ACTIVATION_TOKEN");
        if (fake_ != nullptr) {
            const QMutexLocker lock(&fake_->mutex);
            fake_->notified.clear();
            fake_->portalNotifications.clear();
            fake_->denyNotifications = false;
            fake_->portalSecret = QByteArray("fake-only-app-master-secret-for-test");
            fake_->secretOptions.clear();
            fake_->calls.clear();
            fake_->background.clear();
            fake_->answer = 0;
            fake_->offersShortcuts = true;
        }
    }

    void nobodysTextBecomesMarkup()
    {
        const auto service = createFreedesktopNotificationService(nullptr);
        QVERIFY(service->available());
        DesktopNotification n;
        n.key = QStringLiteral("k");
        n.title = QStringLiteral("Mia <b>");
        n.body = QStringLiteral("a < b & <a href=\"x\">c</a>");
        n.subtitle = QStringLiteral("@<img src=x>@example.org");
        n.target = QStringLiteral("status:1");
        service->post(n);
        QTRY_COMPARE(count(), 1);
        const QMutexLocker lock(&fake_->mutex);
        QCOMPARE(fake_->notified.at(0).at(4).toString(),
                 QStringLiteral("@&lt;img src=x&gt;@example.org\n"
                                "a &lt; b &amp; &lt;a href=&quot;x&quot;&gt;c&lt;/a&gt;"));
    }

    void aClickBringsItsActivationToken()
    {
        const auto service = createFreedesktopNotificationService(nullptr);
        DesktopNotification n;
        n.key = QStringLiteral("k");
        n.title = QStringLiteral("Mia");
        n.target = QStringLiteral("status:7");
        QSignalSpy activated(service.get(), &NotificationService::activated);
        service->post(n);
        QTRY_COMPARE(count(), 1);
        QTest::qWait(50);   // the reply with the id
        const auto say = [this](const QString& name, const QString& text) {
            QDBusMessage signal = QDBusMessage::createSignal(
                QStringLiteral("/org/freedesktop/Notifications"), kNotifications, name);
            signal << uint(42) << text;
            desktopBus_->send(signal);
        };
        say(QStringLiteral("ActivationToken"), QStringLiteral("tok-1"));
        say(QStringLiteral("ActionInvoked"), QStringLiteral("default"));
        QTRY_COMPARE(activated.count(), 1);
        QCOMPARE(activated.at(0).at(0).toString(), QStringLiteral("status:7"));
        QCOMPARE(qgetenv("XDG_ACTIVATION_TOKEN"), QByteArray("tok-1"));
    }

    void portalNotificationActionsAndDenial()
    {
        auto service = createPortalNotificationService();
        QVERIFY(service->available());
        DesktopNotification n;
        n.key = QStringLiteral("group");
        n.title = QStringLiteral("Title");
        n.body = QStringLiteral("<b>literal</b>");
        n.target = QStringLiteral("status:7");
        n.payload = QStringLiteral("local-only");
        n.actions.append({QStringLiteral("reply"), QStringLiteral("Reply"), true, {}, {}});
        QSignalSpy opened(service.get(), &NotificationService::activated);
        QSignalSpy action(service.get(), &NotificationService::actionTriggered);
        service->post(n);
        QTRY_VERIFY(called(QStringLiteral("AddNotification")));
        QString id;
        {
            const QMutexLocker lock(&fake_->mutex);
            const auto args = fake_->portalNotifications.constFirst();
            id = args.at(0).toString();
            const auto fields = qdbus_cast<QVariantMap>(args.at(1));
            QCOMPARE(fields.value(QStringLiteral("body")).toString(), n.body);
            QVERIFY(!fields.contains(QStringLiteral("icon")));
            QVERIFY(!fields.contains(QStringLiteral("markup-body")));
            const auto buttons = qdbus_cast<QList<QVariantMap>>(fields.value(QStringLiteral("buttons")));
            QCOMPARE(buttons.size(), 1);
            QCOMPARE(buttons.first().value(QStringLiteral("action")).toString(), QStringLiteral("reply"));
        }
        const auto invoke = [this](const QString& key, const QString& name) {
            auto signal = QDBusMessage::createSignal(kPortalPath, QStringLiteral("org.freedesktop.portal.Notification"),
                                                     QStringLiteral("ActionInvoked"));
            signal << key << name << QVariantList{};
            desktopBus_->send(signal);
        };
        invoke(QStringLiteral("foreign"), QStringLiteral("default"));
        invoke(id, QStringLiteral("unknown"));
        invoke(id, QStringLiteral("default"));
        invoke(id, QStringLiteral("reply"));
        QTRY_COMPARE(opened.size(), 1);
        QTRY_COMPARE(action.size(), 1);
        QCOMPARE(action.at(0).at(1).toString(), n.payload);
        QCOMPARE(action.at(0).at(2).toString(), QString());
        service->withdraw(n.key);
        QTRY_VERIFY(called(QStringLiteral("RemoveNotification")));
        invoke(id, QStringLiteral("reply"));
        QTest::qWait(50);
        QCOMPARE(action.size(), 1);
        {
            const QMutexLocker lock(&fake_->mutex);
            fake_->denyNotifications = true;
        }
        service->post(n);
        QTRY_VERIFY(!service->available());
        QVERIFY(!called(QStringLiteral("Notify")));
    }

    void snapUsesScopedDesktopPortals()
    {
        const QByteArray original = qgetenv("SNAP_NAME");
        qputenv("SNAP_NAME", QByteArrayLiteral("aloha-social"));
        const auto restore = qScopeGuard([original] {
            if (original.isNull()) {
                qunsetenv("SNAP_NAME");
            } else {
                qputenv("SNAP_NAME", original);
            }
        });
#if defined(Q_OS_LINUX)
        // The production factory must choose the scoped vault rather than
        // asking Secret Service directly, even with no keyring permission.
        QVERIFY(dynamic_cast<PortalCredentialStore*>(&CredentialStore::instance()) != nullptr);
#endif
        auto service = createFreedesktopNotificationService(nullptr);
        QVERIFY(service->available());
        DesktopNotification n;
        n.key = QStringLiteral("snap-test");
        n.title = QStringLiteral("Aloha Social Snap");
        n.body = QStringLiteral("Scoped notification");
        service->post(n);
        QTRY_VERIFY(called(QStringLiteral("AddNotification")));
        QVERIFY(!called(QStringLiteral("Notify")));
        {
            const QMutexLocker lock(&fake_->mutex);
            fake_->denyNotifications = true;
        }
        service->post(n);
        QTRY_VERIFY(!service->available());
        QVERIFY(!called(QStringLiteral("Notify")));
    }

    void transitionalVaultMigrationKeepsLegacyUntilSignOut()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        MemoryCredentialStore old;
        const QString service = QStringLiteral("test");
        const QString key = QStringLiteral("uuid");
        const QString secret = QStringLiteral("old password");
        QVERIFY(old.store(service, key, secret));
        {
            PortalCredentialStore transitional(directory.path(), 5000, &old);
            QCOMPARE(transitional.retrieve(service, key).value_or(QString()), secret);
            QCOMPARE(old.retrieve(service, key).value_or(QString()), secret);
        }
        {
            PortalCredentialStore restricted(directory.path(), 5000);
            QCOMPARE(restricted.retrieve(service, key).value_or(QString()), secret);
            QVERIFY(restricted.remove(service, key));
        }
        PortalCredentialStore rollback(directory.path(), 5000, &old);
        QVERIFY(!rollback.retrieve(service, key));
        QVERIFY(!rollback.lastReadFailed());
    }

    void portalVaultSurvivesRestartAndRejectsTampering()
    {
        QTemporaryDir vaultDir;
        QVERIFY(vaultDir.isValid());
        const QString service = QStringLiteral("test-service");
        const QString first = QStringLiteral("first");
        const QString value = QStringLiteral("very private token");
        {
            PortalCredentialStore vault(vaultDir.path(), 5000);
            QVERIFY(vault.store(service, first, value));
            QVERIFY(vault.isSecure());
            QVERIFY(vault.store(service, QStringLiteral("second"), QStringLiteral("second token")));
            QCOMPARE(vault.retrieve(service, first).value_or(QString()), value);
        }
        QFile file(vaultDir.filePath(QStringLiteral("credentials.vault")));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QByteArray original = file.readAll();
        file.close();
        QVERIFY(!original.contains(value.toUtf8()));
        QVERIFY(!(file.permissions() & QFileDevice::ReadOther));
        {
            PortalCredentialStore vault(vaultDir.path(), 5000);
            QCOMPARE(vault.retrieve(service, first).value_or(QString()), value);
            const QMutexLocker lock(&fake_->mutex);
            QCOMPARE(fake_->secretOptions.value(QStringLiteral("token")).toString(), QStringLiteral("test-portal-token"));
        }
        setAnswer(1);
        {
            PortalCredentialStore locked(vaultDir.path(), 5000);
            QVERIFY(!locked.retrieve(service, first));
            QVERIFY(locked.lastReadFailed());
            QVERIFY(!locked.store(service, first, QStringLiteral("session-only")));
            QCOMPARE(locked.retrieve(service, first).value_or(QString()), QStringLiteral("session-only"));
        }
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), original);
        file.close();
        setAnswer(0);
        {
            const QMutexLocker lock(&fake_->mutex);
            fake_->portalSecret = QByteArrayLiteral("short");
        }
        {
            PortalCredentialStore incorrect(vaultDir.path(), 5000);
            QVERIFY(!incorrect.retrieve(service, first));
            QVERIFY(incorrect.lastReadFailed());
            QVERIFY(!incorrect.store(service, first, QStringLiteral("new")));
        }
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), original);
        file.close();
        {
            const QMutexLocker lock(&fake_->mutex);
            fake_->portalSecret = QByteArrayLiteral("different-valid-sized-secret-for-test");
        }
        {
            PortalCredentialStore wrong(vaultDir.path(), 5000);
            QVERIFY(!wrong.retrieve(service, first));
            QVERIFY(wrong.lastReadFailed());
            QVERIFY(!wrong.remove(service, first));
        }
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), original);
        file.close();
        {
            const QMutexLocker lock(&fake_->mutex);
            fake_->portalSecret = QByteArrayLiteral("fake-only-app-master-secret-for-test");
        }
        {
            PortalCredentialStore vault(vaultDir.path(), 5000);
            QCOMPARE(vault.retrieve(service, first).value_or(QString()), value);
            QVERIFY(vault.remove(service, first));
            QVERIFY(!vault.retrieve(service, first));
            QCOMPARE(vault.retrieve(service, QStringLiteral("second")).value_or(QString()), QStringLiteral("second token"));
        }
        QVERIFY(file.open(QIODevice::ReadWrite));
        QVERIFY(file.seek(file.size() - 1));
        const char flipped = static_cast<char>(file.read(1).at(0) ^ 1);
        QVERIFY(file.seek(file.size() - 1));
        QCOMPARE(file.write(&flipped, 1), 1);
        file.close();
        PortalCredentialStore corrupt(vaultDir.path(), 5000);
        QVERIFY(!corrupt.retrieve(service, QStringLiteral("second")));
        QVERIFY(corrupt.lastReadFailed());
    }

    void theShortcutIsGrantedWithTheKeyTheDesktopChose()
    {
        PortalGlobalShortcut shortcut;
        QCOMPARE(shortcut.keyText(), shortcut.GlobalShortcut::keyText());
        QSignalSpy resolved(&shortcut, &GlobalShortcut::resolved);
        QSignalSpy activated(&shortcut, &GlobalShortcut::activated);
        QVERIFY(shortcut.setEnabled(true));
        QTRY_COMPARE(resolved.count(), 1);
        QCOMPARE(resolved.at(0).at(0).toBool(), true);
        QCOMPARE(shortcut.keyText(), QStringLiteral("Super+N"));

        QDBusMessage pressed = QDBusMessage::createSignal(
            kPortalPath, QStringLiteral("org.freedesktop.portal.GlobalShortcuts"),
            QStringLiteral("Activated"));
        pressed << QVariant::fromValue(QDBusObjectPath(FakeDesktop::session()))
                << QStringLiteral("new-post") << qulonglong(1)
                << QVariantMap{{QStringLiteral("activation_token"), QStringLiteral("tok-2")}};
        desktopBus_->send(pressed);
        QTRY_COMPARE(activated.count(), 1);
        QCOMPARE(qgetenv("XDG_ACTIVATION_TOKEN"), QByteArray("tok-2"));

        shortcut.setEnabled(false);
        QTRY_VERIFY(called(QStringLiteral("Close")));
        desktopBus_->send(pressed);
        QTest::qWait(50);
        QCOMPARE(activated.count(), 1);
    }

    void aRefusedShortcutIsSaidAndCanBeAskedForAgain()
    {
        setAnswer(1);
        PortalGlobalShortcut shortcut;
        QSignalSpy resolved(&shortcut, &GlobalShortcut::resolved);
        QVERIFY(shortcut.setEnabled(true));
        QTRY_COMPARE(resolved.count(), 1);
        QCOMPARE(resolved.at(0).at(0).toBool(), false);

        setAnswer(0);
        shortcut.setEnabled(false);
        QVERIFY(shortcut.setEnabled(true));
        QTRY_COMPARE(resolved.count(), 2);
        QCOMPARE(resolved.at(1).at(0).toBool(), true);

        // Taken away in the desktop's own settings.
        QDBusMessage closed = QDBusMessage::createSignal(
            FakeDesktop::session(), QStringLiteral("org.freedesktop.portal.Session"),
            QStringLiteral("Closed"));
        desktopBus_->send(closed);
        QTRY_COMPARE(resolved.count(), 3);
        QCOMPARE(resolved.at(2).at(0).toBool(), false);
    }

    void aDesktopWithoutThePortalHasNoShortcut()
    {
        {
            const QMutexLocker lock(&fake_->mutex);
            fake_->offersShortcuts = false;
        }
        PortalGlobalShortcut shortcut;
        QVERIFY(!shortcut.available());
        QVERIFY(!shortcut.setEnabled(true));
    }

    void openAtLoginGoesThroughThePortal()
    {
        PortalAutostart autostart;
        QStringList answers;
        autostart.setAnswerHandler([&answers](const QString& error) { answers << error; });
        QVERIFY(autostart.available());
        QCOMPARE(autostart.state(), AutostartService::State::Off);
        QVERIFY(autostart.setEnabled(true));
        QCOMPARE(autostart.state(), AutostartService::State::On);   // while it is being asked
        QTRY_COMPARE(answers, QStringList{QString()});
        QCOMPARE(PortalAutostart().state(), AutostartService::State::On);
        {
            const QMutexLocker lock(&fake_->mutex);
            QCOMPARE(fake_->background.value(QStringLiteral("autostart")).toBool(), true);
            QCOMPARE(fake_->background.value(QStringLiteral("commandline")).toStringList(),
                     (QStringList{QStringLiteral("alohasocial"), QStringLiteral("--background")}));
        }
        QVERIFY(autostart.setEnabled(false));
        QTRY_COMPARE(answers.size(), 2);
        QCOMPARE(answers.at(1), QString());
        QCOMPARE(autostart.state(), AutostartService::State::Off);

        setAnswer(1);
        QVERIFY(autostart.setEnabled(true));
        QTRY_COMPARE(answers.size(), 3);
        QVERIFY(!answers.at(2).isEmpty());
        QCOMPARE(autostart.state(), AutostartService::State::Off);
    }

    void theMediaControlsCanAskForTheWindow_data()
    {
        QTest::addColumn<QByteArray>("snapName");
        QTest::addColumn<QString>("serviceName");
        QTest::newRow("native") << QByteArray()
            << QStringLiteral("org.mpris.MediaPlayer2.com.nextcloud.AlohaSocial");
        QTest::newRow("strict-snap") << QByteArray("aloha-social")
            << QStringLiteral("org.mpris.MediaPlayer2.aloha-social");
    }

    void theMediaControlsCanAskForTheWindow()
    {
        QFETCH(QByteArray, snapName);
        QFETCH(QString, serviceName);
        const QByteArray original = qgetenv("SNAP_NAME");
        qputenv("SNAP_NAME", snapName);
        const auto restore = qScopeGuard([original] {
            if (original.isNull()) {
                qunsetenv("SNAP_NAME");
            } else {
                qputenv("SNAP_NAME", original);
            }
        });
        const auto service = NowPlayingService::create();
        QVERIFY(service->available());
        QSignalSpy raised(service.get(), &NowPlayingService::raiseRequested);
        QSignalSpy next(service.get(), &NowPlayingService::nextRequested);
        const auto call = [this, serviceName](const QString& interface, const QString& method) {
            desktopBus_->asyncCall(QDBusMessage::createMethodCall(
                serviceName,
                QStringLiteral("/org/mpris/MediaPlayer2"), interface, method));
        };
        call(QStringLiteral("org.mpris.MediaPlayer2"), QStringLiteral("Raise"));
        call(QStringLiteral("org.mpris.MediaPlayer2.Player"), QStringLiteral("Next"));
        QTRY_COMPARE(raised.count(), 1);
        QTRY_COMPARE(next.count(), 1);
    }

    void aSecondLaunchHandsItsActivationTokenOver()
    {
        const QString key = QStringLiteral("aloha-test-%1").arg(QCoreApplication::applicationPid());
        SingleInstance first(key);
        QVERIFY(first.listen());
        QSignalSpy received(&first, &SingleInstance::received);
        qputenv("XDG_ACTIVATION_TOKEN", "tok-3");
        const QStringList arguments{QStringLiteral("alohasocial"), QStringLiteral("--compose")};
        std::unique_ptr<QThread> launch(QThread::create([key, arguments] {
            SingleInstance second(key);
            second.forwardToRunning(arguments, 2000);
        }));
        launch->start();
        QTRY_COMPARE(received.count(), 1);
        QVERIFY(launch->wait(5000));
        QCOMPARE(received.at(0).at(0).toStringList(), arguments);
        QCOMPARE(qgetenv("XDG_ACTIVATION_TOKEN"), QByteArray("tok-3"));
    }

private:
    int count() const
    {
        const QMutexLocker lock(&fake_->mutex);
        return static_cast<int>(fake_->notified.size());
    }
    bool called(const QString& method) const
    {
        const QMutexLocker lock(&fake_->mutex);
        return fake_->calls.contains(method);
    }
    void setAnswer(uint answer)
    {
        const QMutexLocker lock(&fake_->mutex);
        fake_->answer = answer;
    }

    QTemporaryDir dir_;
    QProcess daemon_;
    QThread worker_;
    FakeDesktop* fake_ = nullptr;
    std::optional<QDBusConnection> desktopBus_;
};

QTEST_GUILESS_MAIN(LinuxDesktopTest)
#include "tst_LinuxDesktop.moc"

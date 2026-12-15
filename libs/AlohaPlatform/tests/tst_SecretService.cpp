// SPDX-License-Identifier: GPL-3.0-or-later
// The Linux credential store against a private dbus-daemon and a small
// in-process Secret Service, so the run never touches a real keyring. It
// builds on macOS too (QtDBus + Homebrew's dbus-daemon) and is skipped where
// no dbus-daemon is installed.

#include "SecretServiceCredentialStore.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusVariant>
#include <QDBusVirtualObject>
#include <QMutex>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QThread>
#include <QtTest>

namespace {

struct Secret {
    QDBusObjectPath session;
    QByteArray parameters;
    QByteArray value;
    QString contentType;
};

QDBusArgument& operator<<(QDBusArgument& arg, const Secret& s)
{
    arg.beginStructure();
    arg << s.session << s.parameters << s.value << s.contentType;
    arg.endStructure();
    return arg;
}

const QDBusArgument& operator>>(const QDBusArgument& arg, Secret& s)
{
    arg.beginStructure();
    arg >> s.session >> s.parameters >> s.value >> s.contentType;
    arg.endStructure();
    return arg;
}

using StringMap = QMap<QString, QString>;
using SecretMap = QMap<QDBusObjectPath, Secret>;

}  // namespace

Q_DECLARE_METATYPE(Secret)
Q_DECLARE_METATYPE(SecretMap)

namespace {

const QString kRoot = QStringLiteral("/org/freedesktop/secrets");
const QString kCollection = kRoot + QStringLiteral("/collection/login");

struct Item {
    QString path;
    StringMap attributes;
    QString label;
    QByteArray value;
    bool locked = false;
};

/// Just enough of the Secret Service spec for the calls the store makes.
class FakeSecretService : public QDBusVirtualObject {
public:
    mutable QMutex mutex;
    QList<Item> items;
    QSet<QString> openSessions;
    bool collectionLocked = false;
    bool dismissPrompts = false;
    int promptsShown = 0;
    int nextId = 1;

    QString introspect(const QString&) const override { return {}; }

    bool handleMessage(const QDBusMessage& msg, const QDBusConnection& conn) override
    {
        QMutexLocker lock(&mutex);
        const QString member = msg.member();
        const QString path = msg.path();
        const QVariantList args = msg.arguments();
        QDBusMessage reply = msg.createReply();

        if (path == kRoot && member == QLatin1String("OpenSession")) {
            if (args.value(0).toString() != QLatin1String("plain")) {
                conn.send(msg.createErrorReply(QStringLiteral("org.freedesktop.DBus.Error.NotSupported"),
                                               QStringLiteral("algorithm")));
                return true;
            }
            const QString session = kRoot + QStringLiteral("/session/") + QString::number(nextId++);
            openSessions.insert(session);
            reply << QVariant::fromValue(QDBusVariant(QString()))
                  << QVariant::fromValue(QDBusObjectPath(session));
        } else if (member == QLatin1String("Close")) {
            openSessions.remove(path);
        } else if (path == kRoot && member == QLatin1String("ReadAlias")) {
            reply << QVariant::fromValue(QDBusObjectPath(kCollection));
        } else if (path == kRoot && member == QLatin1String("SearchItems")) {
            const auto wanted = qdbus_cast<StringMap>(args.value(0));
            QList<QDBusObjectPath> unlocked;
            QList<QDBusObjectPath> locked;
            for (const Item& item : std::as_const(items)) {
                bool match = true;
                for (auto it = wanted.cbegin(); it != wanted.cend(); ++it) {
                    match = match && item.attributes.value(it.key()) == it.value();
                }
                if (match) {
                    (item.locked || collectionLocked ? locked : unlocked)
                        << QDBusObjectPath(item.path);
                }
            }
            reply << QVariant::fromValue(unlocked) << QVariant::fromValue(locked);
        } else if (path == kRoot && member == QLatin1String("Unlock")) {
            const auto objects = qdbus_cast<QList<QDBusObjectPath>>(args.value(0));
            bool anyLocked = false;
            for (const auto& o : objects) {
                anyLocked = anyLocked || (o.path() == kCollection && collectionLocked)
                            || isLocked(o.path());
            }
            if (anyLocked) {
                reply << QVariant::fromValue(QList<QDBusObjectPath>{})
                      << QVariant::fromValue(QDBusObjectPath(
                             kRoot + QStringLiteral("/prompt/") + QString::number(nextId++)));
            } else {
                reply << QVariant::fromValue(objects)
                      << QVariant::fromValue(QDBusObjectPath(QStringLiteral("/")));
            }
        } else if (path.startsWith(kRoot + QStringLiteral("/prompt/"))
                   && member == QLatin1String("Prompt")) {
            ++promptsShown;
            conn.send(reply);
            if (!dismissPrompts) {
                collectionLocked = false;
                for (Item& item : items) {
                    item.locked = false;
                }
            }
            auto done = QDBusMessage::createSignal(path, QStringLiteral("org.freedesktop.Secret.Prompt"),
                                                   QStringLiteral("Completed"));
            done << dismissPrompts
                 << QVariant::fromValue(QDBusVariant(QVariant::fromValue(QList<QDBusObjectPath>{})));
            conn.send(done);
            return true;
        } else if (path == kCollection && member == QLatin1String("CreateItem")) {
            if (collectionLocked) {
                conn.send(msg.createErrorReply(QStringLiteral("org.freedesktop.Secret.Error.IsLocked"),
                                               QStringLiteral("locked")));
                return true;
            }
            const auto props = qdbus_cast<QVariantMap>(args.value(0));
            const auto attributes = qdbus_cast<StringMap>(
                props.value(QStringLiteral("org.freedesktop.Secret.Item.Attributes")).value<QDBusArgument>());
            const auto secret = qdbus_cast<Secret>(args.value(1));
            if (!openSessions.contains(secret.session.path())) {
                conn.send(msg.createErrorReply(QStringLiteral("org.freedesktop.Secret.Error.NoSession"),
                                               QStringLiteral("session")));
                return true;
            }
            Item* target = nullptr;
            if (args.value(2).toBool()) {
                for (Item& item : items) {
                    if (item.attributes == attributes) {
                        target = &item;
                    }
                }
            }
            if (target == nullptr) {
                items.append(Item{kCollection + QStringLiteral("/") + QString::number(nextId++),
                                  attributes, {}, {}, false});
                target = &items.last();
            }
            target->label = props.value(QStringLiteral("org.freedesktop.Secret.Item.Label")).toString();
            target->value = secret.value;
            reply << QVariant::fromValue(QDBusObjectPath(target->path))
                  << QVariant::fromValue(QDBusObjectPath(QStringLiteral("/")));
        } else if (path == kRoot && member == QLatin1String("GetSecrets")) {
            const auto wanted = qdbus_cast<QList<QDBusObjectPath>>(args.value(0));
            const auto session = qdbus_cast<QDBusObjectPath>(args.value(1));
            SecretMap out;
            for (const Item& item : std::as_const(items)) {
                if (wanted.contains(QDBusObjectPath(item.path)) && !item.locked && !collectionLocked
                    && openSessions.contains(session.path())) {
                    out.insert(QDBusObjectPath(item.path),
                               Secret{session, {}, item.value, QStringLiteral("text/plain")});
                }
            }
            reply << QVariant::fromValue(out);
        } else if (member == QLatin1String("Delete")) {
            items.removeIf([&](const Item& i) { return i.path == path; });
            reply << QVariant::fromValue(QDBusObjectPath(QStringLiteral("/")));
        } else {
            return false;
        }
        conn.send(reply);
        return true;
    }

private:
    bool isLocked(const QString& path) const
    {
        for (const Item& item : items) {
            if (item.path == path) {
                return item.locked || collectionLocked;
            }
        }
        return false;
    }
};

}  // namespace

using aloha::platform::SecretServiceCredentialStore;

class tst_SecretService : public QObject {
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void cleanupTestCase();
    void init();

    void notAvailableWithoutAProvider();
    void storesRetrievesAndOverwrites();
    void keepsServicesAndAccountsApart();
    void removesAndToleratesMissingItems();
    void unlocksALockedCollectionThroughThePrompt();
    void failsWhenThePromptIsDismissed();
    void unlocksALockedItemToReadIt();

private:
    QTemporaryDir dir_;
    QProcess daemon_;
    QString address_;
    QThread worker_;
    FakeSecretService* fake_ = nullptr;
    std::optional<QDBusConnection> serviceBus_;
    std::optional<QDBusConnection> clientBus_;
};

void tst_SecretService::initTestCase()
{
    qDBusRegisterMetaType<Secret>();
    qDBusRegisterMetaType<SecretMap>();
    qDBusRegisterMetaType<StringMap>();

    const QString exe = QStandardPaths::findExecutable(QStringLiteral("dbus-daemon"));
    if (exe.isEmpty()) {
        QSKIP("dbus-daemon is not installed");
    }
    QFile config(dir_.filePath(QStringLiteral("bus.conf")));
    QVERIFY(config.open(QIODevice::WriteOnly));
    config.write(R"(<!DOCTYPE busconfig PUBLIC "-//freedesktop//DTD D-Bus Bus Configuration 1.0//EN"
 "http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd">
<busconfig>
  <type>session</type>
  <listen>unix:tmpdir=/tmp</listen>
  <auth>EXTERNAL</auth>
  <policy context="default">
    <allow send_destination="*" eavesdrop="true"/>
    <allow eavesdrop="true"/>
    <allow own="*"/>
  </policy>
</busconfig>
)");
    config.close();
    daemon_.start(exe, {QStringLiteral("--config-file=") + config.fileName(),
                        QStringLiteral("--nofork"), QStringLiteral("--print-address=1")});
    QVERIFY(daemon_.waitForStarted());
    QVERIFY(daemon_.waitForReadyRead(10000));
    address_ = QString::fromUtf8(daemon_.readLine()).trimmed();
    QVERIFY(!address_.isEmpty());

    serviceBus_ = QDBusConnection::connectToBus(address_, QStringLiteral("fake-secrets"));
    clientBus_ = QDBusConnection::connectToBus(address_, QStringLiteral("client"));
    QVERIFY(serviceBus_->isConnected());
    QVERIFY(clientBus_->isConnected());

    // The service answers on its own thread: the store's calls block the
    // test thread, exactly as they block the GUI thread in the app.
    fake_ = new FakeSecretService;
    QVERIFY(serviceBus_->registerVirtualObject(kRoot, fake_, QDBusConnection::SubPath));
    fake_->moveToThread(&worker_);
    worker_.start();
}

void tst_SecretService::cleanupTestCase()
{
    if (serviceBus_) {
        serviceBus_->unregisterObject(kRoot, QDBusConnection::UnregisterTree);
        QDBusConnection::disconnectFromBus(QStringLiteral("fake-secrets"));
        QDBusConnection::disconnectFromBus(QStringLiteral("client"));
    }
    worker_.quit();
    worker_.wait();
    delete fake_;
    daemon_.kill();
    daemon_.waitForFinished();
}

void tst_SecretService::init()
{
    if (fake_ == nullptr) {
        return;
    }
    QVERIFY(serviceBus_->registerService(QStringLiteral("org.freedesktop.secrets")));
    QMutexLocker lock(&fake_->mutex);
    fake_->items.clear();
    fake_->collectionLocked = false;
    fake_->dismissPrompts = false;
    fake_->promptsShown = 0;
}

void tst_SecretService::notAvailableWithoutAProvider()
{
    SecretServiceCredentialStore store(*clientBus_);
    QVERIFY(store.available());
    QVERIFY(serviceBus_->unregisterService(QStringLiteral("org.freedesktop.secrets")));
    QVERIFY(!store.available());
    QVERIFY(!store.store(QStringLiteral("svc"), QStringLiteral("a"), QStringLiteral("x")));
    QCOMPARE(store.retrieve(QStringLiteral("svc"), QStringLiteral("a")), std::nullopt);
}

void tst_SecretService::storesRetrievesAndOverwrites()
{
    SecretServiceCredentialStore store(*clientBus_);
    const QString svc = QString::fromLatin1(aloha::platform::CredentialStore::kTokenService);
    QVERIFY(store.store(svc, QStringLiteral("uuid-1"), QStringLiteral("tök€n-1")));
    QCOMPARE(store.retrieve(svc, QStringLiteral("uuid-1")), QStringLiteral("tök€n-1"));

    QVERIFY(store.store(svc, QStringLiteral("uuid-1"), QStringLiteral("token-2")));
    QCOMPARE(store.retrieve(svc, QStringLiteral("uuid-1")), QStringLiteral("token-2"));

    QMutexLocker lock(&fake_->mutex);
    QCOMPARE(fake_->items.size(), 1);  // replaced, not duplicated
    const Item& item = fake_->items.first();
    QCOMPARE(item.attributes.value(QStringLiteral("xdg:schema")),
             QStringLiteral("com.nextcloud.AlohaSocial"));
    QCOMPARE(item.attributes.value(QStringLiteral("service")), svc);
    QCOMPARE(item.attributes.value(QStringLiteral("account")), QStringLiteral("uuid-1"));
    QVERIFY(!item.label.isEmpty());
    QVERIFY(fake_->openSessions.isEmpty());  // every session closed again
}

void tst_SecretService::keepsServicesAndAccountsApart()
{
    SecretServiceCredentialStore store(*clientBus_);
    QVERIFY(store.store(QStringLiteral("token"), QStringLiteral("a"), QStringLiteral("ta")));
    QVERIFY(store.store(QStringLiteral("token"), QStringLiteral("b"), QStringLiteral("tb")));
    QVERIFY(store.store(QStringLiteral("client"), QStringLiteral("a"), QStringLiteral("ca")));
    QCOMPARE(store.retrieve(QStringLiteral("token"), QStringLiteral("a")), QStringLiteral("ta"));
    QCOMPARE(store.retrieve(QStringLiteral("token"), QStringLiteral("b")), QStringLiteral("tb"));
    QCOMPARE(store.retrieve(QStringLiteral("client"), QStringLiteral("a")), QStringLiteral("ca"));
    QCOMPARE(store.retrieve(QStringLiteral("client"), QStringLiteral("b")), std::nullopt);
}

void tst_SecretService::removesAndToleratesMissingItems()
{
    SecretServiceCredentialStore store(*clientBus_);
    QVERIFY(store.store(QStringLiteral("token"), QStringLiteral("a"), QStringLiteral("ta")));
    QVERIFY(store.store(QStringLiteral("token"), QStringLiteral("b"), QStringLiteral("tb")));
    QVERIFY(store.remove(QStringLiteral("token"), QStringLiteral("a")));
    QCOMPARE(store.retrieve(QStringLiteral("token"), QStringLiteral("a")), std::nullopt);
    QCOMPARE(store.retrieve(QStringLiteral("token"), QStringLiteral("b")), QStringLiteral("tb"));
    QVERIFY(store.remove(QStringLiteral("token"), QStringLiteral("never-stored")));
}

void tst_SecretService::unlocksALockedCollectionThroughThePrompt()
{
    {
        QMutexLocker lock(&fake_->mutex);
        fake_->collectionLocked = true;
    }
    SecretServiceCredentialStore store(*clientBus_);
    QVERIFY(store.store(QStringLiteral("token"), QStringLiteral("a"), QStringLiteral("ta")));
    QCOMPARE(fake_->promptsShown, 1);
    QCOMPARE(store.retrieve(QStringLiteral("token"), QStringLiteral("a")), QStringLiteral("ta"));
    QCOMPARE(fake_->promptsShown, 1);  // unlocked now, no second prompt
}

void tst_SecretService::failsWhenThePromptIsDismissed()
{
    {
        QMutexLocker lock(&fake_->mutex);
        fake_->collectionLocked = true;
        fake_->dismissPrompts = true;
    }
    SecretServiceCredentialStore store(*clientBus_);
    store.setPromptTimeout(5000);
    QVERIFY(!store.store(QStringLiteral("token"), QStringLiteral("a"), QStringLiteral("ta")));
    QCOMPARE(fake_->promptsShown, 1);
    QMutexLocker lock(&fake_->mutex);
    QVERIFY(fake_->items.isEmpty());
}

void tst_SecretService::unlocksALockedItemToReadIt()
{
    SecretServiceCredentialStore store(*clientBus_);
    QVERIFY(store.store(QStringLiteral("token"), QStringLiteral("a"), QStringLiteral("ta")));
    {
        QMutexLocker lock(&fake_->mutex);
        fake_->items.first().locked = true;  // e.g. the keyring locked after idle
    }
    QCOMPARE(store.retrieve(QStringLiteral("token"), QStringLiteral("a")), QStringLiteral("ta"));
    QCOMPARE(fake_->promptsShown, 1);
}

QTEST_GUILESS_MAIN(tst_SecretService)
#include "tst_SecretService.moc"

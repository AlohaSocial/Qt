// SPDX-License-Identifier: GPL-3.0-or-later
#include "SecretServiceCredentialStore.h"

#include <QDBusArgument>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusVariant>
#include <QEventLoop>
#include <QMap>
#include <QObject>
#include <QTimer>

namespace {

/// The spec's Secret struct, (oayays).
struct SecretStruct {
    QDBusObjectPath session;
    QByteArray parameters;
    QByteArray value;
    QString contentType;
};

QDBusArgument& operator<<(QDBusArgument& arg, const SecretStruct& s)
{
    arg.beginStructure();
    arg << s.session << s.parameters << s.value << s.contentType;
    arg.endStructure();
    return arg;
}

const QDBusArgument& operator>>(const QDBusArgument& arg, SecretStruct& s)
{
    arg.beginStructure();
    arg >> s.session >> s.parameters >> s.value >> s.contentType;
    arg.endStructure();
    return arg;
}

using StringMap = QMap<QString, QString>;
using SecretMap = QMap<QDBusObjectPath, SecretStruct>;

}  // namespace

Q_DECLARE_METATYPE(SecretStruct)
Q_DECLARE_METATYPE(SecretMap)

namespace aloha::platform {
namespace {

constexpr auto kService = "org.freedesktop.secrets";
constexpr auto kServicePath = "/org/freedesktop/secrets";
constexpr auto kServiceIface = "org.freedesktop.Secret.Service";
constexpr auto kCollectionIface = "org.freedesktop.Secret.Collection";
constexpr auto kItemIface = "org.freedesktop.Secret.Item";
constexpr auto kPromptIface = "org.freedesktop.Secret.Prompt";
constexpr auto kSessionIface = "org.freedesktop.Secret.Session";
constexpr auto kSchema = "com.nextcloud.AlohaSocial";
constexpr int kCallTimeoutMs = 10000;

void registerTypes()
{
    static const bool once = [] {
        qDBusRegisterMetaType<SecretStruct>();
        qDBusRegisterMetaType<SecretMap>();
        qDBusRegisterMetaType<StringMap>();
        return true;
    }();
    Q_UNUSED(once);
}

bool isRoot(const QDBusObjectPath& path)
{
    return path.path().isEmpty() || path.path() == QLatin1String("/");
}

/// Waits for a prompt's Completed signal (spec: Prompt.Completed(b, v)).
class PromptWaiter : public QObject {
    Q_OBJECT
public:
    QEventLoop loop;
    bool completed = false;
    bool dismissed = true;

public Q_SLOTS:
    void onCompleted(bool wasDismissed, const QDBusVariant&)
    {
        completed = true;
        dismissed = wasDismissed;
        loop.quit();
    }
};

StringMap attributesFor(const QString& service, const QString& key)
{
    return {{QStringLiteral("xdg:schema"), QLatin1String(kSchema)},
            {QStringLiteral("service"), service},
            {QStringLiteral("account"), key}};
}

}  // namespace

SecretServiceCredentialStore::SecretServiceCredentialStore(QDBusConnection bus)
    : bus_(std::move(bus))
{
    registerTypes();
}

bool SecretServiceCredentialStore::available() const
{
    if (!bus_.isConnected()) {
        return false;
    }
    const QDBusObjectPath session = openSession();
    if (isRoot(session)) {
        return false;
    }
    closeSession(session);
    return true;
}

QString SecretServiceCredentialStore::describe() const
{
    return QObject::tr("your system keyring");
}

QDBusObjectPath SecretServiceCredentialStore::openSession() const
{
    // "plain": the secret crosses the session bus unencrypted. The bus is
    // private to this login session, and it is what libsecret falls back to
    // as well; the transport encryption the spec offers protects against
    // nothing a process able to read the bus could not already do.
    auto call = QDBusMessage::createMethodCall(
        QLatin1String(kService), QLatin1String(kServicePath),
        QLatin1String(kServiceIface), QStringLiteral("OpenSession"));
    call << QStringLiteral("plain") << QVariant::fromValue(QDBusVariant(QString()));
    const QDBusMessage reply = bus_.call(call, QDBus::Block, kCallTimeoutMs);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().size() < 2) {
        return {};
    }
    return qdbus_cast<QDBusObjectPath>(reply.arguments().at(1));
}

void SecretServiceCredentialStore::closeSession(const QDBusObjectPath& session) const
{
    if (isRoot(session)) {
        return;
    }
    auto call = QDBusMessage::createMethodCall(
        QLatin1String(kService), session.path(), QLatin1String(kSessionIface),
        QStringLiteral("Close"));
    bus_.call(call, QDBus::Block, kCallTimeoutMs);
}

bool SecretServiceCredentialStore::completePrompt(const QDBusObjectPath& prompt) const
{
    if (isRoot(prompt)) {
        return true;
    }
    // The keyring asks the person for its password. This waits for that
    // answer in a local event loop, the way a modal dialog would.
    PromptWaiter waiter;
    bus_.connect(QLatin1String(kService), prompt.path(), QLatin1String(kPromptIface),
                 QStringLiteral("Completed"), &waiter,
                 SLOT(onCompleted(bool, QDBusVariant)));
    auto call = QDBusMessage::createMethodCall(
        QLatin1String(kService), prompt.path(), QLatin1String(kPromptIface),
        QStringLiteral("Prompt"));
    call << QString();
    const QDBusMessage reply = bus_.call(call, QDBus::Block, kCallTimeoutMs);
    if (reply.type() == QDBusMessage::ReplyMessage && !waiter.completed) {
        QTimer::singleShot(promptTimeoutMs_, &waiter.loop, &QEventLoop::quit);
        waiter.loop.exec();
    }
    bus_.disconnect(QLatin1String(kService), prompt.path(),
                    QLatin1String(kPromptIface), QStringLiteral("Completed"),
                    &waiter, SLOT(onCompleted(bool, QDBusVariant)));
    return waiter.completed && !waiter.dismissed;
}

bool SecretServiceCredentialStore::unlock(const QList<QDBusObjectPath>& objects) const
{
    if (objects.isEmpty()) {
        return true;
    }
    auto call = QDBusMessage::createMethodCall(
        QLatin1String(kService), QLatin1String(kServicePath),
        QLatin1String(kServiceIface), QStringLiteral("Unlock"));
    call << QVariant::fromValue(objects);
    const QDBusMessage reply = bus_.call(call, QDBus::Block, kCallTimeoutMs);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().size() < 2) {
        return false;
    }
    const auto unlocked = qdbus_cast<QList<QDBusObjectPath>>(reply.arguments().at(0));
    const auto prompt = qdbus_cast<QDBusObjectPath>(reply.arguments().at(1));
    if (unlocked.size() == objects.size()) {
        return true;
    }
    return completePrompt(prompt);
}

QList<QDBusObjectPath> SecretServiceCredentialStore::search(const QString& service,
                                                            const QString& key,
                                                            bool unlockLocked) const
{
    auto call = QDBusMessage::createMethodCall(
        QLatin1String(kService), QLatin1String(kServicePath),
        QLatin1String(kServiceIface), QStringLiteral("SearchItems"));
    call << QVariant::fromValue(attributesFor(service, key));
    const QDBusMessage reply = bus_.call(call, QDBus::Block, kCallTimeoutMs);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().size() < 2) {
        readFailed_ = true;
        return {};
    }
    auto items = qdbus_cast<QList<QDBusObjectPath>>(reply.arguments().at(0));
    const auto locked = qdbus_cast<QList<QDBusObjectPath>>(reply.arguments().at(1));
    if (!locked.isEmpty()) {
        if (!unlockLocked || unlock(locked)) {
            items += locked;
        } else {
            readFailed_ = true;   // there, but the keyring stayed locked
        }
    }
    return items;
}

bool SecretServiceCredentialStore::store(const QString& service, const QString& key,
                                         const QString& secret)
{
    // The default collection ("login" on GNOME) is the one unlocked with the
    // desktop login, so most people never see a prompt.
    auto alias = QDBusMessage::createMethodCall(
        QLatin1String(kService), QLatin1String(kServicePath),
        QLatin1String(kServiceIface), QStringLiteral("ReadAlias"));
    alias << QStringLiteral("default");
    const QDBusMessage aliasReply = bus_.call(alias, QDBus::Block, kCallTimeoutMs);
    if (aliasReply.type() != QDBusMessage::ReplyMessage || aliasReply.arguments().isEmpty()) {
        return false;
    }
    const auto collection = qdbus_cast<QDBusObjectPath>(aliasReply.arguments().at(0));
    if (isRoot(collection) || !unlock({collection})) {
        return false;
    }

    const QDBusObjectPath session = openSession();
    if (isRoot(session)) {
        return false;
    }
    QVariantMap properties;
    properties.insert(QStringLiteral("org.freedesktop.Secret.Item.Label"),
                      QObject::tr("Aloha Social sign-in"));
    properties.insert(QStringLiteral("org.freedesktop.Secret.Item.Attributes"),
                      QVariant::fromValue(attributesFor(service, key)));
    const SecretStruct value{session, {}, secret.toUtf8(),
                             QStringLiteral("text/plain; charset=utf8")};

    auto create = QDBusMessage::createMethodCall(
        QLatin1String(kService), collection.path(), QLatin1String(kCollectionIface),
        QStringLiteral("CreateItem"));
    // replace = true: a second sign-in to the same account overwrites the
    // item with the same attributes instead of adding a duplicate.
    create << properties << QVariant::fromValue(value) << true;
    const QDBusMessage reply = bus_.call(create, QDBus::Block, kCallTimeoutMs);
    bool ok = reply.type() == QDBusMessage::ReplyMessage && reply.arguments().size() >= 2;
    if (ok) {
        ok = completePrompt(qdbus_cast<QDBusObjectPath>(reply.arguments().at(1)));
    }
    closeSession(session);
    return ok;
}

std::optional<QString> SecretServiceCredentialStore::retrieve(const QString& service,
                                                              const QString& key)
{
    readFailed_ = false;
    const QList<QDBusObjectPath> items = search(service, key, true);
    if (items.isEmpty()) {
        return std::nullopt;
    }
    readFailed_ = true;   // from here on the item exists: nothing back is a failure
    const QDBusObjectPath session = openSession();
    if (isRoot(session)) {
        return std::nullopt;
    }
    auto call = QDBusMessage::createMethodCall(
        QLatin1String(kService), QLatin1String(kServicePath),
        QLatin1String(kServiceIface), QStringLiteral("GetSecrets"));
    call << QVariant::fromValue(QList<QDBusObjectPath>{items.first()})
         << QVariant::fromValue(session);
    const QDBusMessage reply = bus_.call(call, QDBus::Block, kCallTimeoutMs);
    closeSession(session);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty()) {
        return std::nullopt;
    }
    const auto secrets = qdbus_cast<SecretMap>(reply.arguments().at(0));
    const auto it = secrets.constFind(items.first());
    if (it == secrets.constEnd()) {
        return std::nullopt;
    }
    readFailed_ = false;
    return QString::fromUtf8(it->value);
}

bool SecretServiceCredentialStore::remove(const QString& service, const QString& key)
{
    // Deleting does not need the secret, so locked items are not unlocked
    // first — the provider prompts itself if it insists.
    bool ok = true;
    for (const QDBusObjectPath& item : search(service, key, false)) {
        auto call = QDBusMessage::createMethodCall(
            QLatin1String(kService), item.path(), QLatin1String(kItemIface),
            QStringLiteral("Delete"));
        const QDBusMessage reply = bus_.call(call, QDBus::Block, kCallTimeoutMs);
        ok = ok && reply.type() == QDBusMessage::ReplyMessage
             && (reply.arguments().isEmpty()
                 || completePrompt(qdbus_cast<QDBusObjectPath>(reply.arguments().at(0))));
    }
    return ok;
}

}  // namespace aloha::platform

#include "CredentialStore_secretservice.moc"

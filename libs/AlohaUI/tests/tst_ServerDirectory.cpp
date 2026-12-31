// SPDX-License-Identifier: GPL-3.0-or-later
// The servers of the Aloha Directory: which lists are believed, what is kept
// of them, the order, and asking a server before it is offered. The directory
// is never asked, and no browser is opened.

#include "DirectoryFixtures.h"

#include "aloha/network/testing/MockServer.h"
#include "aloha/platform/AppIdentity.h"

#include <QDir>
#include <QMetaProperty>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>

using namespace aloha;
using models::DirectoryServer;
using network::ListProblem;
using network::testing::MockServer;
using testing::FixtureVerifier;
using testing::directoryFile;
using testing::signedList;
using ui::ServerDirectory;

namespace {

const QString kKeysPath = QStringLiteral("/lists/v1/keys.json");
const QString kServersPath = QStringLiteral("/lists/v1/servers.json");
const QString kInstancePath = QStringLiteral("/api/v2/instance");

/// A web server on this computer that notes what it is asked.
class Listener : public QTcpServer {
public:
    QList<QByteArray> requests;
    QHash<QByteArray, QByteArray> pages;
    Listener()
    {
        listen(QHostAddress::LocalHost);
        connect(this, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket* socket = nextPendingConnection()) {
                connect(socket, &QTcpSocket::readyRead, socket, [this, socket] {
                    requests << socket->readAll();
                    const QByteArray body = pages.value(requests.last().split(' ').value(1));
                    socket->write("HTTP/1.1 200 OK\r\nSet-Cookie: who=you\r\nETag: \"you\"\r\nContent-Length: "
                                  + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
                    socket->disconnectFromHost();
                });
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            }
        });
    }
};

QJsonObject payload(const QString& list, qint64 serial, const QJsonObject& more,
                    const QString& issued = QStringLiteral("2026-11-14T02:00:00Z"))
{
    QJsonObject o{{QStringLiteral("list"), list}, {QStringLiteral("version"), 1}, {QStringLiteral("serial"), serial},
                  {QStringLiteral("issued_at"), issued}, {QStringLiteral("expires_at"), QStringLiteral("2026-12-14T02:00:00Z")}};
    for (auto it = more.begin(); it != more.end(); ++it) {
        o.insert(it.key(), it.value());
    }
    return o;
}

QJsonObject keyEntry(const QString& kid, const QByteArray& key, const QString& status = QStringLiteral("active"))
{
    return {{QStringLiteral("alg"), QStringLiteral("Ed25519")}, {QStringLiteral("kid"), kid},
            {QStringLiteral("public_key"), QString::fromLatin1(testing::base64Url(key))}, {QStringLiteral("status"), status}};
}

QJsonObject entry(const QString& domain, const QJsonObject& more = {})
{
    QJsonObject o{{QStringLiteral("domain"), domain}, {QStringLiteral("name"), domain},
                  {QStringLiteral("languages"), QJsonArray{QStringLiteral("en")}},
                  {QStringLiteral("signup"), QJsonObject{{QStringLiteral("mode"), QStringLiteral("open")},
                                                         {QStringLiteral("state"), QStringLiteral("open")},
                                                         {QStringLiteral("capacity"), QStringLiteral("plenty")}}}};
    for (auto it = more.begin(); it != more.end(); ++it) {
        o.insert(it.key(), it.value());
    }
    return o;
}

/// What /api/v2/instance says about signing up.
QByteArray registrations(const QJsonValue& enabled, const QString& url = {})
{
    return QJsonDocument(QJsonObject{{QStringLiteral("registrations"),
                                      QJsonObject{{QStringLiteral("enabled"), enabled}, {QStringLiteral("url"), url}}}}).toJson();
}

}  // namespace

class TestServerDirectory : public QObject {
    Q_OBJECT

private:
    FixtureVerifier verifier_;
    QDateTime now_;
    std::unique_ptr<QTemporaryDir> folder_;
    std::unique_ptr<MockServer> server_;
    QList<QUrl> browser_;
    const QByteArray listKey_ = QByteArray(32, 'a');
    const QByteArray otherKey_ = QByteArray(32, 'b');

    std::unique_ptr<ServerDirectory> make()
    {
        auto d = std::make_unique<ServerDirectory>(server_.get());
        d->setTrust(testing::testTrust(&verifier_, &now_));
        d->setFolder(folder_->path());
        d->setLanguage(QStringLiteral("de"));
        d->setUrlOpener([this](const QUrl& url) { browser_.append(url); });
        return d;
    }
    /// The directory publishes these from now on.
    void publish(const QByteArray& keys, const QByteArray& servers)
    {
        server_ = std::make_unique<MockServer>(MockServer::Flavour::NextcloudRewritten);
        server_->answerNext("GET", kKeysPath, 200, keys, 100);
        server_->answerNext("GET", kServersPath, 200, servers, 100);
    }
    void publishFiles(const char* keys, const char* servers)
    {
        publish(directoryFile(QString::fromLatin1(keys)), directoryFile(QString::fromLatin1(servers)));
    }
    static void load(ServerDirectory& d)
    {
        d.open();
        QTRY_VERIFY(!d.loading());
    }
    /// Opens a new directory on what is published and kept.
    std::unique_ptr<ServerDirectory> loaded()
    {
        auto d = make();
        load(*d);
        return d;
    }
    static QStringList domains(const ServerDirectory& d)
    {
        QStringList out;
        for (const QVariant& row : d.servers()) {
            out.append(row.toMap().value(QStringLiteral("domain")).toString());
        }
        return out;
    }
    static QVariantMap rowOf(const ServerDirectory& d, const QString& domain)
    {
        for (const QVariant& row : d.servers()) {
            if (row.toMap().value(QStringLiteral("domain")) == domain) {
                return row.toMap();
            }
        }
        return {};
    }
    void answerChoice(const QByteArray& body, int status = 200)
    {
        server_->answerNext("GET", kInstancePath, status, body);
    }
    [[nodiscard]] QByteArray ownKeys(qint64 serial, const QJsonArray& keys) const
    {
        return signedList(payload(QStringLiteral("keys"), serial, {{QStringLiteral("keys"), keys}}),
                          {{QStringLiteral("test-root"), testing::testRootKey()}});
    }
    static QByteArray ownServers(qint64 serial, const QJsonArray& entries, const network::ListKeys& keys)
    {
        return signedList(payload(QStringLiteral("servers"), serial, {{QStringLiteral("entries"), entries}}), keys);
    }

private Q_SLOTS:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("AlohaTests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_ServerDirectory"));
        QLocale::setDefault(QLocale(QLocale::English));
        QVERIFY(!directoryFile(QStringLiteral("verified-signatures.json")).isEmpty());
    }
    void init()
    {
        now_ = testing::directoryTime();
        folder_ = std::make_unique<QTemporaryDir>();
        browser_.clear();
        publishFiles("keys.json", "servers.json");
    }

    // ---- Which lists are believed -----------------------------------------

    void aGenuineListIsShownInOrder()
    {
        const auto d = loaded();
        QCOMPARE(d->error(), QString());
        QCOMPARE(d->note(), QString());
        QCOMPARE(d->listed(), 4);
        // German first, then by name; the full one last.
        QCOMPARE(domains(*d), (QStringList{QStringLiteral("hallo.example.org"), QStringLiteral("atelier.example.com"),
                                           QStringLiteral("reef.example.net"), QStringLiteral("full.example.org")}));
        const QVariantMap first = d->servers().first().toMap();
        QCOMPARE(first.value(QStringLiteral("suggested")).toBool(), true);
        QCOMPARE(first.value(QStringLiteral("languages")).toString(), QStringLiteral("German, English"));
        QCOMPARE(first.value(QStringLiteral("country")).toString(), QStringLiteral("Germany"));
        QCOMPARE(first.value(QStringLiteral("joining")).toString(), QStringLiteral("Sign-up with approval · Plenty of places"));
        QCOMPARE(first.value(QStringLiteral("operatorName")).toString(), QStringLiteral("Example e.V."));
        QCOMPARE(rowOf(*d, QStringLiteral("atelier.example.com")).value(QStringLiteral("joining")).toString(),
                 QStringLiteral("Open sign-up · A few places left"));
        const QVariantMap last = d->servers().last().toMap();
        QCOMPARE(last.value(QStringLiteral("joining")).toString(), QStringLiteral("Full"));
        QCOMPARE(last.value(QStringLiteral("joinable")).toBool(), false);
        QCOMPARE(last.value(QStringLiteral("suggested")).toBool(), false);
    }

    void blueskyIsSaidAndFiltered()
    {
        const auto d = loaded();
        QCOMPARE(rowOf(*d, QStringLiteral("atelier.example.com")).value(QStringLiteral("bluesky")).toString(),
                 QStringLiteral("Works with Bluesky"));
        QCOMPARE(rowOf(*d, QStringLiteral("reef.example.net")).value(QStringLiteral("bluesky")).toString(),
                 QStringLiteral("No Bluesky"));
        QVERIFY(!d->blueskyOnly());
        d->setBlueskyOnly(true);
        QCOMPARE(domains(*d), (QStringList{QStringLiteral("hallo.example.org"), QStringLiteral("atelier.example.com")}));
        QCOMPARE(d->listed(), 4);
        d->open();
        QVERIFY(!d->blueskyOnly());
        QCOMPARE(d->servers().size(), 4);
    }

    void whatDoesNotVerifyIsNeverShown_data()
    {
        QTest::addColumn<QByteArray>("keys");
        QTest::addColumn<QByteArray>("servers");
        const QByteArray keys = directoryFile(QStringLiteral("keys.json"));
        const QByteArray servers = directoryFile(QStringLiteral("servers.json"));
        QTest::newRow("tampered list") << keys << directoryFile(QStringLiteral("servers-tampered.json"));
        // The live key set is signed by a root this test does not trust.
        QTest::newRow("wrong root") << directoryFile(QStringLiteral("live-keys.json"))
                                    << directoryFile(QStringLiteral("live-servers.json"));
        QTest::newRow("wrong list key") << keys << directoryFile(QStringLiteral("live-servers.json"));
        QTest::newRow("keys as servers") << keys << keys;
        QTest::newRow("list key revoked") << directoryFile(QStringLiteral("keys-revoked.json")) << servers;
        QTest::newRow("not JSON") << keys << QByteArray("<html>Welcome to the hotel</html>");
        QTest::newRow("no signature") << keys << QByteArray(R"({"payload":"e30","signatures":[]})");
        QTest::newRow("too large") << keys << servers + QByteArray(8'000'000, ' ');
        QTest::newRow("issued tomorrow") << keys
            << signedList(payload(QStringLiteral("servers"), 9, {}, QStringLiteral("2026-11-15T02:00:00Z")),
                          {{QStringLiteral("test-list-a"), network::decodePublicKey(QStringLiteral("iojj3XQJ8ZX9UtstPLpdcspnCb8dlBIb83SIAbQPb1w"))}});
    }
    void whatDoesNotVerifyIsNeverShown()
    {
        QFETCH(QByteArray, keys);
        QFETCH(QByteArray, servers);
        publish(keys, servers);
        const auto d = loaded();
        QVERIFY(d->servers().isEmpty());
        QCOMPARE(d->listed(), 0);
        QVERIFY(!d->error().isEmpty());
        QVERIFY(!QFile::exists(folder_->filePath(QStringLiteral("servers.json"))));
        // The keys and the list are asked for once more, and then no more.
        QVERIFY(server_->requestsTo("GET", kKeysPath).size() <= 2);
        QVERIFY(server_->requestsTo("GET", kServersPath).size() <= 2);
    }

    // The same lists with the verifier the app has, as nobody replaced it.
    void theAppsOwnVerifierDecidesTheSame_data()
    {
        QTest::addColumn<QString>("keys");
        QTest::addColumn<QString>("servers");
        QTest::addColumn<int>("listed");
        QTest::newRow("genuine") << QStringLiteral("keys.json") << QStringLiteral("servers.json") << 4;
        QTest::newRow("tampered") << QStringLiteral("keys.json") << QStringLiteral("servers-tampered.json") << 0;
        QTest::newRow("wrong root") << QStringLiteral("live-keys.json") << QStringLiteral("live-servers.json") << 0;
        QTest::newRow("revoked") << QStringLiteral("keys-revoked.json") << QStringLiteral("servers.json") << 0;
    }
    void theAppsOwnVerifierDecidesTheSame()
    {
        QFETCH(QString, keys);
        QFETCH(QString, servers);
        QFETCH(int, listed);
        publish(directoryFile(keys), directoryFile(servers));
        auto d = make();
        d->setTrust(testing::testTrust(platform::SignatureVerifier::system(), &now_));
        load(*d);
        QCOMPARE(d->listed(), listed);
        QCOMPARE(d->error().isEmpty(), listed > 0);
    }

    void theAppsOwnVerifierAgreesWithNode()
    {
        // Every signature of every file, with every key that is known.
        const auto text = [](const QJsonValue& value) {
            return QByteArray::fromBase64(value.toString().toLatin1(), QByteArray::Base64UrlEncoding);
        };
        network::ListKeys keys = ServerDirectory::builtInTrust().rootKeys;
        keys.insert(QStringLiteral("test-root"), testing::testRootKey());
        for (const char* name : {"keys.json", "live-keys.json"}) {
            const QJsonObject envelope = QJsonDocument::fromJson(directoryFile(QString::fromLatin1(name))).object();
            const QJsonArray listed = QJsonDocument::fromJson(text(envelope.value(u"payload"))).object().value(u"keys").toArray();
            for (const QJsonValue& key : listed) {
                keys.insert(key[u"kid"].toString(), network::decodePublicKey(key[u"public_key"].toString()));
            }
        }
        const platform::SignatureVerifier& own = *platform::SignatureVerifier::system();
        int valid = 0;
        for (const char* name : {"keys.json", "keys-revoked.json", "servers.json", "servers-older.json",
                                 "servers-tampered.json", "live-keys.json", "live-servers.json"}) {
            const QJsonObject envelope = QJsonDocument::fromJson(directoryFile(QString::fromLatin1(name))).object();
            const QByteArray message = text(envelope.value(u"payload"));
            const QJsonArray signatures = envelope.value(u"signatures").toArray();
            QVERIFY2(!signatures.isEmpty(), name);
            for (const QJsonValue& entry : signatures) {
                for (const QByteArray& key : std::as_const(keys)) {
                    const bool recorded = verifier_.verify(message, text(entry[u"sig"]), key);
                    QVERIFY2(own.verify(message, text(entry[u"sig"]), key) == recorded, name);
                    valid += recorded ? 1 : 0;
                }
            }
        }
        QCOMPARE(valid, 6);
    }

    void theLiveListVerifiesWithThePinnedKey()
    {
        publishFiles("live-keys.json", "live-servers.json");
        now_ = QDateTime::fromString(QStringLiteral("2026-12-31T12:00:00Z"), Qt::ISODate);
        auto d = make();
        ServerDirectory::Trust trust = ServerDirectory::builtInTrust();
        QCOMPARE(trust.rootKeys.size(), 1);
        trust.clock = [this] { return now_; };
        d->setTrust(trust);
        load(*d);
        // Nobody listed yet: an empty list, and nothing wrong with it.
        QCOMPARE(d->error(), QString());
        QCOMPARE(d->note(), QString());
        QCOMPARE(d->listed(), 0);
        QVERIFY(d->servers().isEmpty());
        QVERIFY(QFile::exists(folder_->filePath(QStringLiteral("servers.json"))));
    }

    void withoutAVerifierNothingIsAskedAndNothingOffered()
    {
        ServerDirectory d(server_.get());
        d.setFolder(folder_->path());
        ServerDirectory::Trust none = ServerDirectory::builtInTrust();
        none.verifier = nullptr;
        d.setTrust(none);
        QVERIFY(!d.offered());
        d.open();
        d.reload();
        QVERIFY(!d.loading());
        QVERIFY(server_->requests().isEmpty());
    }

    void qmlCannotReachTheKeys()
    {
        const QMetaObject& meta = ServerDirectory::staticMetaObject;
        for (int i = meta.methodOffset(); i < meta.methodCount(); ++i) {
            const QByteArray name = meta.method(i).name().toLower();
            QVERIFY2(!name.contains("trust") && !name.contains("key") && !name.contains("address"), name);
        }
        for (int i = meta.propertyOffset(); i < meta.propertyCount(); ++i) {
            QVERIFY2(!meta.property(i).isWritable() || meta.property(i).name() == QByteArray("blueskyOnly"),
                     meta.property(i).name());
        }
    }

    // ---- What is kept ------------------------------------------------------

    void anOlderListIsRefusedAndTheKeptOneStays()
    {
        loaded();
        publishFiles("keys.json", "servers-older.json");
        const auto d = loaded();
        QCOMPARE(d->listed(), 4);
        QCOMPARE(d->error(), QString());
        QVERIFY2(d->note().contains(QStringLiteral("could not be updated")), qPrintable(d->note()));
        QFile kept(folder_->filePath(QStringLiteral("servers.json")));
        QVERIFY(kept.open(QIODevice::ReadOnly));
        QCOMPARE(kept.readAll(), directoryFile(QStringLiteral("servers.json")));
        // On its own it is a genuine list.
        folder_ = std::make_unique<QTemporaryDir>();
        QCOMPARE(loaded()->listed(), 4);
    }

    void aRevokedKeyTakesTheKeptListWithIt()
    {
        QCOMPARE(loaded()->listed(), 4);
        publishFiles("keys-revoked.json", "servers.json");
        const auto d = loaded();
        QCOMPARE(d->listed(), 0);
        QVERIFY(!d->error().isEmpty());
        QVERIFY(!QFile::exists(folder_->filePath(QStringLiteral("servers.json"))));
        // The older key set, in which the key was still good, is a replay.
        publishFiles("keys.json", "servers.json");
        QCOMPARE(loaded()->listed(), 0);
    }

    void aForgedHugeSerialEndsWithItsKey()
    {
        const network::ListKeys stolen{{QStringLiteral("a"), listKey_}};
        publish(ownKeys(1, {keyEntry(QStringLiteral("a"), listKey_)}),
                ownServers(9'000'000'000'000, {entry(QStringLiteral("evil.example"))}, stolen));
        QCOMPARE(domains(*loaded()), QStringList{QStringLiteral("evil.example")});
        publish(ownKeys(2, {keyEntry(QStringLiteral("a"), listKey_, QStringLiteral("revoked")),
                            keyEntry(QStringLiteral("b"), otherKey_)}),
                ownServers(5, {entry(QStringLiteral("good.example"))}, {{QStringLiteral("b"), otherKey_}}));
        QCOMPARE(domains(*loaded()), QStringList{QStringLiteral("good.example")});
    }

    void aKeyEndsWithItsDate()
    {
        QJsonObject key = keyEntry(QStringLiteral("a"), listKey_);
        key.insert(QStringLiteral("not_after"), QStringLiteral("2026-11-20T00:00:00Z"));
        publish(ownKeys(1, {key}), ownServers(5, {entry(QStringLiteral("good.example"))}, {{QStringLiteral("a"), listKey_}}));
        QCOMPARE(loaded()->listed(), 1);
        now_ = now_.addDays(7);
        server_->setOffline(true);
        QCOMPARE(loaded()->listed(), 0);
        key.insert(QStringLiteral("not_after"), QStringLiteral("soon"));
        publish(ownKeys(2, {key}), ownServers(6, {}, {{QStringLiteral("a"), listKey_}}));
        QVERIFY(!loaded()->error().isEmpty());
    }

    void theSameListSignedWithTheNextKeyIsNoReplay()
    {
        const QJsonArray entries{entry(QStringLiteral("good.example"))};
        publish(ownKeys(1, {keyEntry(QStringLiteral("a"), listKey_), keyEntry(QStringLiteral("b"), otherKey_)}),
                ownServers(5, entries, {{QStringLiteral("a"), listKey_}}));
        loaded();
        publish(ownKeys(2, {keyEntry(QStringLiteral("b"), otherKey_)}),
                ownServers(5, entries, {{QStringLiteral("a"), listKey_}, {QStringLiteral("b"), otherKey_}}));
        const auto d = loaded();
        QCOMPARE(d->listed(), 1);
        QCOMPARE(d->note(), QString());
    }

    void anAgeingListIsMarkedAndAfter90DaysGone()
    {
        loaded();
        server_->setOffline(true);
        now_ = testing::directoryTime().addDays(3);
        auto d = loaded();
        QCOMPARE(d->listed(), 4);
        QVERIFY(d->note().contains(QStringLiteral("could not be updated")));

        // Published unchanged, but past its own date.
        publishFiles("keys.json", "servers.json");
        now_ = testing::directoryTime().addDays(40);
        d = loaded();
        QCOMPARE(d->listed(), 4);
        QVERIFY2(d->note().contains(QStringLiteral("may be out of date")), qPrintable(d->note()));

        now_ = testing::directoryTime().addDays(91);
        d = loaded();
        QCOMPARE(d->listed(), 0);
        QVERIFY(!d->error().isEmpty());
        // It still says which lists are older than it.
        QVERIFY(QFile::exists(folder_->filePath(QStringLiteral("servers.json"))));
        server_->setOffline(true);
        d = loaded();
        QCOMPARE(d->listed(), 0);
        QVERIFY(!d->error().isEmpty());
    }

    void aWrongClockDoesNotLoseTheList()
    {
        loaded();
        server_->setOffline(true);
        now_ = testing::directoryTime().addYears(-3);
        QCOMPARE(loaded()->listed(), 0);
        now_ = testing::directoryTime();
        QCOMPARE(loaded()->listed(), 4);
    }

    void aKeptFileThatWasChangedIsNotShown()
    {
        loaded();
        QFile kept(folder_->filePath(QStringLiteral("servers.json")));
        QVERIFY(kept.open(QIODevice::WriteOnly));
        kept.write(directoryFile(QStringLiteral("servers-tampered.json")));
        kept.close();
        server_->setOffline(true);
        const auto d = loaded();
        QCOMPARE(d->listed(), 0);
        QVERIFY(!d->error().isEmpty());
    }

    // ---- What leaves the computer -----------------------------------------

    void nothingIsAskedBeforeTheListIsOpenedAndNotAgainAtOnce()
    {
        const auto d = make();
        QTest::qWait(30);
        QVERIFY(server_->requests().isEmpty());
        load(*d);
        QCOMPARE(server_->requestLog(), (QStringList{QStringLiteral("https://directory.aloha.social/lists/v1/keys.json"),
                                                     QStringLiteral("https://directory.aloha.social/lists/v1/servers.json")}));
        d->open();
        QVERIFY(!d->loading());
        QCOMPARE(server_->requests().size(), 2);
    }

    void theRequestsSayNothingAboutThePerson()
    {
        Listener directory;
        directory.pages = {{"/keys.json", directoryFile(QStringLiteral("keys.json"))},
                           {"/servers.json", directoryFile(QStringLiteral("servers.json"))}};
        ServerDirectory d;
        d.setTrust(testing::testTrust(&verifier_, &now_));
        d.setFolder(folder_->path());
        d.setListAddress(QUrl(QStringLiteral("http://127.0.0.1:%1/").arg(directory.serverPort())));
        load(d);
        QCOMPARE(d.listed(), 4);
        d.reload();
        QTRY_COMPARE(directory.requests.size(), 4);
        for (const QByteArray& request : std::as_const(directory.requests)) {
            QStringList names;
            for (const QByteArray& line : request.split('\n').mid(1)) {
                if (const qsizetype colon = line.indexOf(':'); colon > 0) {
                    names << QString::fromLatin1(line.left(colon)).toLower();
                }
            }
            names.sort();
            // No cookie and no ETag, though the server gave both.
            QCOMPARE(names, (QStringList{QStringLiteral("accept"), QStringLiteral("accept-encoding"),
                                         QStringLiteral("accept-language"), QStringLiteral("connection"),
                                         QStringLiteral("host"), QStringLiteral("user-agent")}));
            QVERIFY(request.toLower().contains("\r\naccept-language: en\r\n"));
            QVERIFY(request.toLower().contains("\r\nuser-agent: " + platform::userAgent().toLower() + "\r\n"));
        }
        QTRY_VERIFY(!d.loading());
    }

    // ---- Entries -----------------------------------------------------------

    void onlyAPlainHostNameIsADomain_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("host");
        const auto bad = [](const char* name, const char* text) { QTest::newRow(name) << QString::fromUtf8(text) << QString(); };
        QTest::newRow("plain") << QStringLiteral("social.example.org") << QStringLiteral("social.example.org");
        QTest::newRow("capitals") << QStringLiteral("Social.Example.org") << QStringLiteral("social.example.org");
        QTest::newRow("international") << QStringLiteral("xn--bcher-kva.example") << QStringLiteral("xn--bcher-kva.example");
        bad("empty", "");
        bad("one label", "localhost");
        bad("an address in numbers", "192.168.1.1");
        bad("a port", "example.org:8443");
        bad("a path", "example.org/login");
        bad("a scheme", "https://example.org");
        bad("a user", "you@example.org");
        bad("a space", "example.org evil.example");
        bad("a line after it", "example.org\n");
        bad("other letters", "еxample.org");
        bad("Kelvin sign", "\u212Aelvin.example");
        bad("a dash first", "-a.example.org");
        bad("an empty label", "a..example.org");
        bad("a dot at the end", "example.org.");
    }
    void onlyAPlainHostNameIsADomain()
    {
        QFETCH(QString, text);
        QTEST(models::plainHostName(text), "host");
        QCOMPARE(DirectoryServer::fromJson(entry(text)).has_value(), !models::plainHostName(text).isEmpty());
    }

    void onlyHttpsAddressesAreLinks_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<bool>("link");
        QTest::newRow("https") << QStringLiteral("https://example.org/terms") << true;
        QTest::newRow("http") << QStringLiteral("http://example.org/terms") << false;
        QTest::newRow("script") << QStringLiteral("javascript:alert(1)") << false;
        QTest::newRow("file") << QStringLiteral("file:///etc/passwd") << false;
        QTest::newRow("a user") << QStringLiteral("https://example.org@evil.example/") << false;
        QTest::newRow("no host") << QStringLiteral("https:///terms") << false;
        QTest::newRow("empty") << QString() << false;
    }
    void onlyHttpsAddressesAreLinks()
    {
        QFETCH(QString, text);
        QTEST(models::httpsAddress(text).has_value(), "link");
        const auto server = DirectoryServer::fromJson(entry(QStringLiteral("a.example"), {{QStringLiteral("terms_url"), text},
                                                                                         {QStringLiteral("privacy_url"), text}}));
        QVERIFY(server.has_value());   // the link goes, the server stays
        QTEST(server->terms.has_value(), "link");
        QTEST(server->privacy.has_value(), "link");
    }

    void strangersWordsAreCutAndCleaned()
    {
        const auto s = DirectoryServer::fromJson(entry(QStringLiteral("a.example"), {
            {QStringLiteral("name"), QStringLiteral("Nice\n\u202Eserver ") + QString(500, u'x')},
            {QStringLiteral("description"), QString(5000, u'y')},
            {QStringLiteral("long_description"), QStringLiteral("One.\nTwo.\u0007") + QString(50000, u'z')},
            {QStringLiteral("languages"), QJsonArray{QStringLiteral("de"), QStringLiteral("de"), QStringLiteral("<b>"), 7}},
            {QStringLiteral("region"), QJsonObject{{QStringLiteral("hosting"), QStringLiteral("Germany")}}},
            {QStringLiteral("something_new"), QJsonObject{}}}));
        QVERIFY(s.has_value());
        QVERIFY(s->name.startsWith(QStringLiteral("Nice server x")));
        QVERIFY(s->name.size() <= 81);
        QVERIFY(s->description.size() <= 301);
        QVERIFY(s->about.startsWith(QStringLiteral("One.\nTwo.z")));
        QVERIFY(s->about.size() <= 3001);
        QCOMPARE(s->languages, QStringList{QStringLiteral("de")});
        QCOMPARE(s->hostedIn, QString());
    }

    void blueskyHasToBeSaid_data()
    {
        QTest::addColumn<QJsonObject>("fields");
        QTest::addColumn<bool>("bluesky");
        const auto atproto = [](const QJsonValue& v) { return QJsonObject{{QStringLiteral("atproto"), v}}; };
        QTest::newRow("yes") << atproto(QJsonObject{{QStringLiteral("enabled"), true}}) << true;
        QTest::newRow("no") << atproto(QJsonObject{{QStringLiteral("enabled"), false}}) << false;
        QTest::newRow("missing") << QJsonObject{} << false;
        QTest::newRow("a word") << atproto(QJsonObject{{QStringLiteral("enabled"), QStringLiteral("true")}}) << false;
        QTest::newRow("not an object") << atproto(true) << false;
    }
    void blueskyHasToBeSaid()
    {
        QFETCH(QJsonObject, fields);
        QTEST(DirectoryServer::fromJson(entry(QStringLiteral("a.example"), fields))->bluesky, "bluesky");
    }

    void theOrderIsTheReaders()
    {
        const auto signUp = [](const char* state, const char* capacity) {
            return QJsonObject{{QStringLiteral("state"), QLatin1String(state)}, {QStringLiteral("capacity"), QLatin1String(capacity)}};
        };
        const QJsonArray german{QStringLiteral("de-AT"), QStringLiteral("en")};
        QList<DirectoryServer> servers = models::directoryServers({
            entry(QStringLiteral("closed.example"), {{QStringLiteral("signup"), signUp("closed", "plenty")}, {QStringLiteral("languages"), german}}),
            entry(QStringLiteral("full.example"), {{QStringLiteral("signup"), signUp("open", "full")}, {QStringLiteral("languages"), german},
                                                   {QStringLiteral("state"), QStringLiteral("featured")}}),
            entry(QStringLiteral("b.example")), entry(QStringLiteral("a.example")),
            entry(QStringLiteral("a.example"), {{QStringLiteral("name"), QStringLiteral("Twice")}}),
            entry(QStringLiteral("heavy.example"), {{QStringLiteral("weight"), 2}, {QStringLiteral("balance"), 0.75}}),
            entry(QStringLiteral("balanced.example"), {{QStringLiteral("weight"), 2}, {QStringLiteral("balance"), 0.25}}),
            entry(QStringLiteral("featured.example"), {{QStringLiteral("state"), QStringLiteral("featured")}}),
            entry(QStringLiteral("german.example"), {{QStringLiteral("languages"), german}}),
            entry(QStringLiteral("not a domain"))});
        models::sortForReader(servers, QStringLiteral("de"));
        QStringList order;
        for (const DirectoryServer& s : std::as_const(servers)) {
            order.append(s.domain.section(u'.', 0, 0));
        }
        QCOMPARE(order, (QStringList{QStringLiteral("german"), QStringLiteral("featured"), QStringLiteral("heavy"),
                                     QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("balanced"),
                                     QStringLiteral("full"), QStringLiteral("closed")}));
    }

    // ---- Choosing one ------------------------------------------------------

    void aServerIsAskedBeforeItIsOffered()
    {
        const auto d = loaded();
        answerChoice(registrations(true, QStringLiteral("https://hallo.example.org/index.php/apps/social/signup")));
        d->choose(QStringLiteral("hallo.example.org"));
        QCOMPARE(d->asking(), QStringLiteral("hallo.example.org"));
        QCOMPARE(d->confirmed(), QString());
        QTRY_COMPARE(d->confirmed(), QStringLiteral("hallo.example.org"));
        QCOMPARE(server_->requestLog().last(), QStringLiteral("https://hallo.example.org/api/v2/instance"));
        QVERIFY(server_->requests().last().authorization.isEmpty());
        QVERIFY(d->hasSignUpPage());
        QVERIFY(browser_.isEmpty());
        d->createAccount();
        QCOMPARE(browser_, QList<QUrl>{QUrl(QStringLiteral("https://hallo.example.org/index.php/apps/social/signup"))});
        d->openTerms(QStringLiteral("hallo.example.org"));
        QCOMPARE(browser_.last(), QUrl(QStringLiteral("https://hallo.example.org/terms")));
        d->unchoose();
        QVERIFY(!d->hasSignUpPage());
        d->createAccount();
        QCOMPARE(browser_.size(), 2);
    }

    void aSignUpPageElsewhereIsNotOpened_data()
    {
        QTest::addColumn<QString>("url");
        QTest::newRow("another host") << QStringLiteral("https://evil.example/signup");
        QTest::newRow("a host below") << QStringLiteral("https://login.hallo.example.org/");
        QTest::newRow("http") << QStringLiteral("http://hallo.example.org/signup");
        QTest::newRow("another port") << QStringLiteral("https://hallo.example.org:8443/signup");
        QTest::newRow("a user") << QStringLiteral("https://hallo.example.org@evil.example/");
        QTest::newRow("none") << QString();
    }
    void aSignUpPageElsewhereIsNotOpened()
    {
        QFETCH(QString, url);
        const auto d = loaded();
        answerChoice(registrations(true, url));
        d->choose(QStringLiteral("hallo.example.org"));
        QTRY_COMPARE(d->confirmed(), QStringLiteral("hallo.example.org"));
        QVERIFY(!d->hasSignUpPage());
        d->createAccount();
        QVERIFY(browser_.isEmpty());
    }

    void aServerThatFilledUpIsSaidAndMovesDown()
    {
        const auto d = loaded();
        answerChoice(registrations(false));
        d->choose(QStringLiteral("hallo.example.org"));
        QTRY_VERIFY(d->full().contains(QStringLiteral("Hallo Hamburg")));
        QCOMPARE(d->confirmed(), QString());
        QCOMPARE(d->servers().first().toMap().value(QStringLiteral("domain")).toString(), QStringLiteral("atelier.example.com"));
        QCOMPARE(d->servers().first().toMap().value(QStringLiteral("suggested")).toBool(), true);
        QCOMPARE(rowOf(*d, QStringLiteral("hallo.example.org")).value(QStringLiteral("joinable")).toBool(), false);
        // Neither it nor the one the list calls full can be chosen.
        const qsizetype asked = server_->requests().size();
        d->choose(QStringLiteral("hallo.example.org"));
        d->choose(QStringLiteral("full.example.org"));
        d->choose(QStringLiteral("unknown.example"));
        QCOMPARE(server_->requests().size(), asked);
    }

    void aServerThatDoesNotAnswerCanBeAskedAgain()
    {
        const auto d = loaded();
        for (const QByteArray& body : {QByteArray("oops"), QByteArray("{}"), registrations(QStringLiteral("yes"))}) {
            answerChoice(body);
            d->choose(QStringLiteral("hallo.example.org"));
            QTRY_VERIFY(!d->chooseError().isEmpty());
            QCOMPARE(d->asking(), QString());
            QCOMPARE(d->confirmed(), QString());
        }
        answerChoice(registrations(true));
        d->choose(QStringLiteral("hallo.example.org"));
        QCOMPARE(d->chooseError(), QString());
        QTRY_COMPARE(d->confirmed(), QStringLiteral("hallo.example.org"));
    }

    void aLateAnswerForAnEarlierChoiceIsDropped()
    {
        const auto d = loaded();
        answerChoice(registrations(true));
        d->choose(QStringLiteral("hallo.example.org"));
        d->unchoose();
        QTest::qWait(30);
        QCOMPARE(d->confirmed(), QString());
    }

    void namesFollowTheReadersLanguage()
    {
        QLocale::setDefault(QLocale(QLocale::German, QLocale::Germany));
        const auto back = qScopeGuard([] { QLocale::setDefault(QLocale(QLocale::English)); });
        const auto d = loaded();
        const QVariantMap first = d->servers().first().toMap();
        QCOMPARE(first.value(QStringLiteral("languages")).toString(), QStringLiteral("Deutsch, English"));
        QCOMPARE(first.value(QStringLiteral("country")).toString(), QStringLiteral("Deutschland"));
    }
};

QTEST_GUILESS_MAIN(TestServerDirectory)
#include "tst_ServerDirectory.moc"

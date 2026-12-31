// SPDX-License-Identifier: GPL-3.0-or-later
// The Aloha Directory's signed lists: only what its keys signed is shown, an
// older list never replaces a newer one, and a stolen key cannot pin the app.
// tests/data/directory-vectors.json holds lists signed with keys made for
// these tests, issued on 15 December 2026. directory-cases.json holds more of
// them, lists the directory's own software signed with a test key, and the
// lists it published on 31 December 2026.

#include "aloha/network/Ed25519.h"
#include "aloha/network/ServerDirectory.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QRandomGenerator>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>

using namespace aloha::network;

namespace {

const QDateTime kNow = QDateTime::fromString(QStringLiteral("2026-12-20T00:00:00Z"), Qt::ISODate);

/// Serves the lists the way the directory does: with an ETag, and 304.
class FakeDirectory : public QTcpServer {
public:
    QHash<QByteArray, QByteArray> files;
    int inFull = 0;

    FakeDirectory()
    {
        connect(this, &QTcpServer::newConnection, this, [this] {
            QTcpSocket* s = nextPendingConnection();
            connect(s, &QTcpSocket::readyRead, this, [this, s] {
                const QByteArray request = s->readAll();
                const QByteArray body = files.value(request.split(' ').value(1).mid(1));
                const QByteArray tag = '"' + QByteArray::number(qHash(body)) + '"';
                QByteArray head;
                QByteArray sent;
                if (body.isEmpty()) {
                    head = "404 Not Found";
                } else if (request.contains(tag)) {
                    head = "304 Not Modified";
                } else {
                    head = "200 OK";
                    sent = body;
                    ++inFull;
                }
                s->write("HTTP/1.1 " + head + "\r\nETag: " + tag + "\r\nContent-Length: "
                         + QByteArray::number(sent.size()) + "\r\nConnection: close\r\n\r\n" + sent);
                s->disconnectFromHost();
            });
        });
        listen(QHostAddress::LocalHost);
    }
    [[nodiscard]] QUrl url() const { return QUrl(QStringLiteral("http://127.0.0.1:%1/").arg(serverPort())); }
};

/// The directory's own address, answered by the fake one.
class Rerouted : public QNetworkAccessManager {
public:
    QUrl to;
    QStringList asked;

protected:
    QNetworkReply* createRequest(Operation op, const QNetworkRequest& request, QIODevice* data) override
    {
        asked.append(request.url().toString());
        QNetworkRequest there(request);
        there.setUrl(to.resolved(QUrl(request.url().fileName())));
        return QNetworkAccessManager::createRequest(op, there, data);
    }
};

}  // namespace

class TestServerDirectory : public QObject {
    Q_OBJECT

    QJsonObject vectors_;
    QJsonObject cases_;
    ServerDirectory::Keys roots_;
    QNetworkAccessManager nam_;
    std::unique_ptr<FakeDirectory> web_;
    QTemporaryDir dir_;

    [[nodiscard]] QByteArray vector(const char* name) const
    {
        return vectors_.value(QLatin1String(name)).toString().toLatin1();
    }

    [[nodiscard]] QByteArray known(const char* name) const
    {
        return cases_.value(QLatin1String(name)).toString().toLatin1();
    }

    /// What one refresh ends with: the domains, or "failed".
    QString refresh(const QString& file, const QDateTime& now = kNow)
    {
        ServerDirectory directory(&nam_, file);
        directory.setSource(web_->url(), roots_);
        return refresh(directory, now);
    }
    QString refresh(ServerDirectory& directory, const QDateTime& now)
    {
        directory.setClock([now] { return now; });
        QString result;
        connect(&directory, &ServerDirectory::ready, this, [&result](const ServerList& list) {
            QStringList domains;
            for (const DirectoryServer& s : list.servers) {
                domains.append(s.domain);
            }
            result = u'[' + domains.join(u' ') + u']';
        });
        connect(&directory, &ServerDirectory::failed, this, [&result] { result = QStringLiteral("failed"); });
        directory.refresh();
        return QTest::qWaitFor([&result] { return !result.isEmpty(); }) ? result : QStringLiteral("timeout");
    }

private Q_SLOTS:
    void initTestCase()
    {
        QFile file(QFINDTESTDATA("data/directory-vectors.json"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        vectors_ = QJsonDocument::fromJson(file.readAll()).object();
        roots_.insert(QStringLiteral("root"),
                      QByteArray::fromBase64(vector("root"), QByteArray::Base64UrlEncoding));
        QFile more(QFINDTESTDATA("data/directory-cases.json"));
        QVERIFY(more.open(QIODevice::ReadOnly));
        cases_ = QJsonDocument::fromJson(more.readAll()).object();
        roots_.insert(QStringLiteral("test-root"),
                      QByteArray::fromBase64(known("root"), QByteArray::Base64UrlEncoding));
        roots_.insert(QStringLiteral("own-root"),
                      QByteArray::fromBase64(known("ownRoot"), QByteArray::Base64UrlEncoding));
    }

    void init()
    {
        web_ = std::make_unique<FakeDirectory>();
        web_->files = {{"keys.json", vector("keys")}, {"servers.json", vector("servers")}};
    }

    // RFC 8032 §7.1, tests 1, 2 and 3.
    void ed25519_data()
    {
        QTest::addColumn<QByteArray>("key");
        QTest::addColumn<QByteArray>("message");
        QTest::addColumn<QByteArray>("signature");
        const auto hex = [](const char* text) { return QByteArray::fromHex(text); };
        QTest::newRow("empty")
            << hex("d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a") << QByteArray()
            << hex("e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555fb8821590a33bacc61e39701cf9b46b"
                   "d25bf5f0595bbe24655141438e7a100b");
        QTest::newRow("one byte")
            << hex("3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c") << hex("72")
            << hex("92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da085ac1e43e15996e458f3613d0f11d8c"
                   "387b2eaeb4302aeeb00d291612bb0c00");
        QTest::newRow("two bytes")
            << hex("fc51cd8e6218a1a38da47ed00230f0580816ed13ba3303ac5deb911548908025") << hex("af82")
            << hex("6291d657deec24024827e69c3abe01a30ce548a284743a445e3680d7db5ac3ac18ff9b538d16f290ae67f760984dc659"
                   "4a7c15e9716ed28dc027beceea1ec40a");
    }
    void ed25519()
    {
        QFETCH(QByteArray, key);
        QFETCH(QByteArray, message);
        QFETCH(QByteArray, signature);
        QVERIFY(verifyEd25519(key, message, signature));
        QVERIFY(!verifyEd25519(key, message + 'x', signature));
        for (const qsizetype at : {0, 31, 32, 63}) {
            QByteArray wrong = signature;
            wrong[at] = char(wrong[at] ^ 1);
            QVERIFY(!verifyEd25519(key, message, wrong));
        }
        QByteArray other = key;
        other[0] = char(other[0] ^ 1);
        QVERIFY(!verifyEd25519(other, message, signature));
        QVERIFY(!verifyEd25519(key.first(31), message, signature));
        QVERIFY(!verifyEd25519(key, message, signature.first(63)));

        // The same signature with the group's order added to its second half.
        const QByteArray order = QByteArray::fromHex(
            "edd3f55c1a631258d69cf7a2def9de1400000000000000000000000000000010");
        QByteArray twisted = signature;
        int carry = 0;
        for (qsizetype i = 0; i < 32; ++i) {
            carry += uchar(twisted[32 + i]) + uchar(order[i]);
            twisted[32 + i] = char(carry & 0xff);
            carry >>= 8;
        }
        QVERIFY(!verifyEd25519(key, message, twisted));
    }

    void onlyWhatTheDirectorySignedCounts()
    {
        const auto keys = ServerDirectory::readKeys(vector("keys"), roots_, kNow);
        QVERIFY(keys);
        const auto list = ServerDirectory::readServers(vector("servers"), keys->keys, kNow);
        QVERIFY(list);
        // The malformed entries are left out, the others are there.
        QCOMPARE(list->servers.size(), 4);
        const DirectoryServer& s = list->servers.first();
        QCOMPARE(s.domain, QStringLiteral("cloud.example"));
        QCOMPARE(s.hostingCountry, QStringLiteral("DE"));
        QCOMPARE(s.operatorName, QStringLiteral("Example e.V."));
        QCOMPARE(s.rules, (QStringList{QStringLiteral("Be kind."), QStringLiteral("No spam.")}));
        QVERIFY(s.approval && s.emailRequired && s.isOpen());

        for (const char* bad : {"serversUnknown", "serversAltered", "serversFuture", "searchList", "keys"}) {
            QVERIFY2(!ServerDirectory::readServers(vector(bad), keys->keys, kNow), bad);
        }
        QVERIFY(!ServerDirectory::readServers("<html>", keys->keys, kNow));
        ServerDirectory::Keys another = roots_;
        another[QStringLiteral("root")][0] = char(another[QStringLiteral("root")][0] ^ 1);
        QVERIFY(!ServerDirectory::readKeys(vector("keys"), another, kNow));
    }

    void theOrderPutsTheirLanguageThenFeaturedFirst()
    {
        const auto keys = ServerDirectory::readKeys(vector("keys"), roots_, kNow);
        const auto list = ServerDirectory::readServers(vector("servers"), keys->keys, kNow);
        const auto first = [&](const char* language) {
            const auto offered = list->offer(QString::fromLatin1(language), {}, *QRandomGenerator::global());
            return offered.size() == 2 ? offered.first().domain : QString::number(offered.size());
        };
        QCOMPARE(first("de"), QStringLiteral("cloud.example"));
        QCOMPARE(first("en"), QStringLiteral("small.example"));
    }

    void theListIsKeptAskedForBrieflyAndUsedOffline()
    {
        const QString file = dir_.filePath(QStringLiteral("kept/servers.json"));
        const QString all = QStringLiteral("[cloud.example small.example full.example closed.example]");
        QCOMPARE(refresh(file), all);
        QCOMPARE(web_->inFull, 2);
        QCOMPARE(refresh(file), all);
        QCOMPARE(web_->inFull, 2);
        web_->files.clear();
        QCOMPARE(refresh(file), all);
        const QDateTime issued = QDateTime::fromString(QStringLiteral("2026-12-15T08:00:00Z"), Qt::ISODate);
        QCOMPARE(refresh(file, issued.addDays(90)), all);
        QCOMPARE(refresh(file, issued.addDays(90).addSecs(1)), QStringLiteral("failed"));
        QCOMPARE(refresh({}), QStringLiteral("failed"));
    }

    void anOlderListDoesNotComeBack()
    {
        const QString file = dir_.filePath(QStringLiteral("older.json"));
        const QString before = refresh(file);
        web_->files["servers.json"] = vector("serversOlder");
        QCOMPARE(refresh(file), before);
        QCOMPARE(refresh({}), QStringLiteral("[delisted.example]"));
    }

    void aRevokedKeyTakesItsListAlong()
    {
        // A forged list with a huge serial must not outlive the stolen key.
        const QString file = dir_.filePath(QStringLiteral("revoked.json"));
        web_->files["servers.json"] = vector("serversForged");
        QCOMPARE(refresh(file), QStringLiteral("[forged.example]"));
        web_->files = {{"keys.json", vector("keysRotated")}, {"servers.json", vector("serversRotated")}};
        QCOMPARE(refresh(file), QStringLiteral("[real.example]"));
        web_->files = {{"keys.json", vector("keys")}, {"servers.json", vector("serversForged")}};
        QCOMPARE(refresh(file), QStringLiteral("[real.example]"));
    }

    void whatTheDirectorysOwnSoftwareSignedIsRead()
    {
        const QString file = dir_.filePath(QStringLiteral("own.json"));
        const QString all =
            QStringLiteral("[atelier.example.com full.example.org hallo.example.org reef.example.net]");
        web_->files = {{"keys.json", known("keys")}, {"servers.json", known("servers")}};
        QCOMPARE(refresh(file), all);
        for (const char* bad : {"serversTampered", "serversOlder", "liveServers"}) {
            web_->files["servers.json"] = known(bad);
            QCOMPARE(refresh(file), all);
        }
        web_->files["servers.json"] = known("serversTampered");
        QCOMPARE(refresh({}), QStringLiteral("failed"));
    }

    void withoutAnActiveKeyTheKeptListIsDropped()
    {
        const QString file = dir_.filePath(QStringLiteral("only.json"));
        web_->files = {{"keys.json", known("keys")}, {"servers.json", known("servers")}};
        QVERIFY(refresh(file) != QStringLiteral("failed"));
        web_->files["keys.json"] = known("keysRevoked");
        QCOMPARE(refresh(file), QStringLiteral("failed"));
        // The key set in which it was still good does not come back.
        web_->files["keys.json"] = known("keys");
        QCOMPARE(refresh(file), QStringLiteral("failed"));
    }

    void aClockSetBackKeepsTheSerials()
    {
        // After the first key set was signed, before the lists that are kept.
        const QDateTime before = QDateTime::fromString(QStringLiteral("2026-11-13T20:00:00Z"), Qt::ISODate);
        const QString file = dir_.filePath(QStringLiteral("clock.json"));
        web_->files = {{"keys.json", known("keys")}, {"servers.json", known("servers")}};
        const QString all = refresh(file);
        QCOMPARE(all.count(u' '), 3);
        QCOMPARE(refresh(file, before), all);
        web_->files.clear();
        QCOMPARE(refresh(file, before), all);
        const auto kept = [&file](const QString& name) {
            QFile f(file);
            return f.open(QIODevice::ReadOnly)
                ? QJsonDocument::fromJson(f.readAll()).object().value(name).toString().toLatin1()
                : QByteArray();
        };
        // An older list that is not from the future at that hour.
        web_->files = {{"keys.json", known("keys")}, {"servers.json", known("serversOlder")}};
        QCOMPARE(refresh(file, before.addSecs(5 * 3600 + 1800)), all);
        QCOMPARE(kept(QStringLiteral("servers")), known("servers"));

        // The key set that revoked the key is not forgotten either.
        web_->files = {{"keys.json", known("keysRevoked")}, {"servers.json", known("servers")}};
        QCOMPARE(refresh(file), QStringLiteral("failed"));
        web_->files["keys.json"] = known("keys");
        QCOMPARE(refresh(file, before), QStringLiteral("failed"));
        QCOMPARE(kept(QStringLiteral("keys")), known("keysRevoked"));
        // What comes from outside may still not be from the future.
        QCOMPARE(refresh({}, before), QStringLiteral("failed"));
    }

    void aKeyEndsWithItsDate()
    {
        const QString file = dir_.filePath(QStringLiteral("dated.json"));
        web_->files = {{"keys.json", known("ownKeys")}, {"servers.json", known("dated")}};
        QCOMPARE(refresh(file), QStringLiteral("[good.example]"));
        web_->files.clear();
        QCOMPARE(refresh(file, kNow.addDays(4)), QStringLiteral("[good.example]"));
        QCOMPARE(refresh(file, kNow.addDays(6)), QStringLiteral("failed"));
        // A date nobody can read is not one in the future.
        web_->files = {{"keys.json", known("ownKeys")}, {"servers.json", known("undated")}};
        QCOMPARE(refresh({}), QStringLiteral("failed"));
    }

    void thePinnedKeyReadsWhatTheDirectoryPublished()
    {
        const QDateTime now = QDateTime::fromString(QStringLiteral("2026-12-31T12:00:00Z"), Qt::ISODate);
        web_->files = {{"keys.json", known("liveKeys")}, {"servers.json", known("liveServers")}};
        Rerouted nam;
        nam.to = web_->url();
        ServerDirectory directory(&nam, {});
        QCOMPARE(refresh(directory, now), QStringLiteral("[]"));
        QCOMPARE(nam.asked, (QStringList{QStringLiteral("https://directory.aloha.social/lists/v1/keys.json"),
                                         QStringLiteral("https://directory.aloha.social/lists/v1/servers.json")}));
        web_->files = {{"keys.json", known("keys")}, {"servers.json", known("servers")}};
        ServerDirectory another(&nam, {});
        QCOMPARE(refresh(another, now), QStringLiteral("failed"));
        QVERIFY(!ServerDirectory::readKeys(known("liveKeys"), roots_, now));
    }

    void onlyHostNamesAndWebPagesAreTaken()
    {
        const auto keys = ServerDirectory::readKeys(known("ownKeys"), roots_, kNow);
        QVERIFY(keys);
        const auto list = ServerDirectory::readServers(known("odd"), keys->keys, kNow);
        QVERIFY(list);
        QStringList domains;
        QStringList linked;
        QStringList bluesky;
        for (const DirectoryServer& s : list->servers) {
            domains.append(s.domain.section(u'.', 0, 0));
            QCOMPARE(s.termsUrl, s.privacyUrl);
            QCOMPARE(s.termsUrl, s.operatorWebsite);
            if (!s.termsUrl.isEmpty()) {
                linked.append(s.termsUrl.toString());
            }
            if (s.bluesky) {
                bluesky.append(s.domain);
            }
        }
        // A bad address goes, its server stays; a bad host name goes with all.
        QCOMPARE(domains.join(u' '),
                 QStringLiteral("link0 link1 link2 link3 link4 link5 link6 yes no word flat"));
        QCOMPARE(linked, QStringList{QStringLiteral("https://good.example/terms")});
        QCOMPARE(bluesky, QStringList{QStringLiteral("yes.example")});
    }

    void anEmptyListIsNotAFailure()
    {
        web_->files["servers.json"] = vector("serversEmpty");
        QCOMPARE(refresh({}), QStringLiteral("[]"));
    }
};

QTEST_GUILESS_MAIN(TestServerDirectory)
#include "tst_ServerDirectory.moc"

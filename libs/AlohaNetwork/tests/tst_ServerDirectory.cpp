// SPDX-License-Identifier: GPL-3.0-or-later
// The Aloha Directory's signed lists: only what its keys signed is shown, an
// older list never replaces a newer one, and a stolen key cannot pin the app.
// tests/data/directory-vectors.json holds lists signed with keys made for
// these tests, issued on 15 December 2026.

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

}  // namespace

class TestServerDirectory : public QObject {
    Q_OBJECT

    QJsonObject vectors_;
    ServerDirectory::Keys roots_;
    QNetworkAccessManager nam_;
    std::unique_ptr<FakeDirectory> web_;
    QTemporaryDir dir_;

    [[nodiscard]] QByteArray vector(const char* name) const
    {
        return vectors_.value(QLatin1String(name)).toString().toLatin1();
    }

    /// What one refresh ends with: the domains, or "failed".
    QString refresh(const QString& file, const QDateTime& now = kNow)
    {
        ServerDirectory directory(&nam_, file);
        directory.setSource(web_->url(), roots_);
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
        QFile file(QStringLiteral(":/test-data/directory-vectors.json"));
        QVERIFY2(file.open(QIODevice::ReadOnly), qPrintable(file.errorString()));
        vectors_ = QJsonDocument::fromJson(file.readAll()).object();
        roots_.insert(QStringLiteral("root"),
                      QByteArray::fromBase64(vector("root"), QByteArray::Base64UrlEncoding));
    }

    void init()
    {
        web_ = std::make_unique<FakeDirectory>();
        web_->files = {{"keys.json", vector("keys")}, {"servers.json", vector("servers")}};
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
        QCOMPARE(refresh(file, kNow.addDays(91)), QStringLiteral("failed"));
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

    void anEmptyListIsNotAFailure()
    {
        web_->files["servers.json"] = vector("serversEmpty");
        QCOMPARE(refresh({}), QStringLiteral("[]"));
    }
};

QTEST_GUILESS_MAIN(TestServerDirectory)
#include "tst_ServerDirectory.moc"

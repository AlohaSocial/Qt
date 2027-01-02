// SPDX-License-Identifier: GPL-3.0-or-later
// The daily question for a newer version, against a small HTTP server on this
// computer. GitHub is never asked, and no browser is opened.

#include "aloha/platform/AppIdentity.h"
#include "aloha/ui/UpdateChecker.h"

#include <QDesktopServices>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>
#include <QTimeZone>

using namespace aloha;

namespace {

class Releases : public QTcpServer {
public:
    QByteArray status = "200 OK";
    QByteArray body;
    QList<QByteArray> requests;

    Releases()
    {
        listen(QHostAddress::LocalHost);
        connect(this, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket* socket = nextPendingConnection()) {
                connect(socket, &QTcpSocket::readyRead, socket, [this, socket] {
                    requests << socket->readAll();
                    socket->write("HTTP/1.1 " + status + "\r\nContent-Length: "
                                  + QByteArray::number(body.size()) + "\r\n\r\n" + body);
                    socket->disconnectFromHost();
                });
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            }
        });
    }
    QUrl url() const { return QUrl(QStringLiteral("http://127.0.0.1:%1/latest").arg(serverPort())); }
};

}  // namespace

class UpdateCheckerTest : public QObject {
    Q_OBJECT

public Q_SLOTS:
    void open(const QUrl& url) { opened_ << url; }

private Q_SLOTS:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("AlohaTests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_UpdateChecker"));
        QDesktopServices::setUrlHandler(QStringLiteral("https"), this, "open");
    }
    void cleanupTestCase() { QDesktopServices::unsetUrlHandler(QStringLiteral("https")); }
    void init()
    {
        QSettings().clear();
        opened_.clear();
    }

    void versionsAreComparedAsNumbers_data()
    {
        QTest::addColumn<QString>("tag");
        QTest::addColumn<bool>("newer");
        QTest::newRow("newer") << "v0.2.0" << true;
        QTest::newRow("without v") << "0.1.1" << true;
        QTest::newRow("ten is more than nine") << "v0.10.0" << true;
        QTest::newRow("the same") << "v0.1.0" << false;
        QTest::newRow("older") << "v0.0.9" << false;
        QTest::newRow("a pre-release") << "v0.2.0-beta1" << false;
        QTest::newRow("no version") << "nightly" << false;
        QTest::newRow("a path") << "v0.2.0/../../evil" << false;
        QTest::newRow("nothing") << "" << false;
    }
    void versionsAreComparedAsNumbers()
    {
        QFETCH(QString, tag);
        QTEST(ui::UpdateChecker::isNewer(tag, QStringLiteral("0.1.0")), "newer");
    }

    void aNewVersionIsSaidOnceAndItsPageOpens()
    {
        Releases server;
        server.body = R"({"tag_name":"v0.2.0","html_url":"https://evil.example/","draft":false,"prerelease":false})";
        ui::UpdateChecker checker(true, QStringLiteral("0.1.0"));
        checker.setEndpoint(server.url());
        QSignalSpy found(&checker, &ui::UpdateChecker::found);
        checker.checkIfDue();
        QTRY_COMPARE(found.count(), 1);
        QCOMPARE(checker.available(), QStringLiteral("0.2.0"));
        checker.openReleasePage();
        QCOMPARE(opened_, QList<QUrl>{QUrl(QStringLiteral("https://github.com/AlohaSocial/Desktop/releases/tag/v0.2.0"))});

        // The next start still knows, without asking or saying it again.
        ui::UpdateChecker next(true, QStringLiteral("0.1.0"));
        QCOMPARE(next.available(), QStringLiteral("0.2.0"));
        // After the update there is nothing left to say.
        ui::UpdateChecker updated(true, QStringLiteral("0.2.0"));
        QCOMPARE(updated.available(), QString());
    }

    void theRequestNamesTheVersionAndNothingElse()
    {
        Releases server;
        server.body = "{}";
        ui::UpdateChecker checker(true, QStringLiteral("0.1.0"));
        checker.setEndpoint(server.url());
        checker.checkIfDue();
        QTRY_COMPARE(server.requests.size(), 1);
        QStringList names;
        for (const QByteArray& line : server.requests.constFirst().split('\n').mid(1)) {
            if (const qsizetype colon = line.indexOf(':'); colon > 0) {
                names << QString::fromLatin1(line.left(colon)).toLower();
            }
        }
        names.sort();
        QCOMPARE(names, (QStringList{QStringLiteral("accept"), QStringLiteral("accept-encoding"),
                                     QStringLiteral("accept-language"), QStringLiteral("connection"),
                                     QStringLiteral("host"), QStringLiteral("user-agent")}));
        // Qt spells the names of headers differently from version to version.
        const QByteArray asked = server.requests.constFirst().toLower();
        QVERIFY(asked.contains("\r\nuser-agent: " + platform::userAgent().toLower() + "\r\n"));
        QVERIFY(asked.contains("\r\naccept-language: en\r\n"));
        QVERIFY(server.requests.constFirst().startsWith("GET /latest HTTP/1.1\r\n"));
    }

    void itAsksOnceADayAlsoWhenTheAnswerFails()
    {
        Releases server;
        server.status = "500 Oh";
        QDateTime now(QDate(2027, 1, 1), QTime(12, 0), QTimeZone::UTC);
        ui::UpdateChecker checker(true, QStringLiteral("0.1.0"));
        checker.setEndpoint(server.url());
        checker.setClock([&now] { return now; });
        checker.checkIfDue();
        QTRY_COMPARE(server.requests.size(), 1);
        now = now.addSecs(23 * 3600);
        checker.checkIfDue();
        QTest::qWait(50);
        QCOMPARE(server.requests.size(), 1);
        now = now.addSecs(2 * 3600);
        checker.checkIfDue();
        QTRY_COMPARE(server.requests.size(), 2);
        // A clock set back does not silence it for years.
        now = now.addYears(-3);
        checker.checkIfDue();
        QTRY_COMPARE(server.requests.size(), 3);
        QCOMPARE(checker.available(), QString());
    }

    void switchedOffOrBuiltWithoutItNothingIsAsked()
    {
        Releases server;
        server.body = R"({"tag_name":"v0.2.0"})";
        ui::UpdateChecker packaged(false, QStringLiteral("0.1.0"));
        packaged.setEndpoint(server.url());
        packaged.checkIfDue();

        ui::UpdateChecker checker(true, QStringLiteral("0.1.0"));
        checker.setEndpoint(server.url());
        checker.setEnabled(false);
        checker.checkIfDue();
        QTest::qWait(50);
        QVERIFY(server.requests.isEmpty());
        QVERIFY(!ui::UpdateChecker(true, QStringLiteral("0.1.0")).enabled());

        checker.setEnabled(true);
        QTRY_COMPARE(server.requests.size(), 1);
        QTRY_COMPARE(checker.available(), QStringLiteral("0.2.0"));
        checker.setEnabled(false);
        QCOMPARE(checker.available(), QString());
    }

private:
    QList<QUrl> opened_;
};

QTEST_GUILESS_MAIN(UpdateCheckerTest)
#include "tst_UpdateChecker.moc"

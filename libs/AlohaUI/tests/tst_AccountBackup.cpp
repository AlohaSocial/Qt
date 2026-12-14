// SPDX-License-Identifier: GPL-3.0-or-later
// The account backup into Nextcloud Files (social#3247): what the server
// says, read field by field; the two choices sent as they change; a server
// without backups shows nothing.
#include "aloha/network/ApiClient.h"
#include "aloha/network/testing/MockServer.h"
#include "aloha/ui/AccountBackup.h"

#include <QJsonDocument>
#include <QSignalSpy>
#include <QTest>

using aloha::network::ApiClient;
using aloha::network::testing::MockServer;
using aloha::ui::AccountBackup;
using aloha::ui::BackupState;

class AccountBackupTest : public QObject {
    Q_OBJECT

    static QJsonObject obj(const char* json) { return QJsonDocument::fromJson(json).object(); }

    static void connect(ApiClient& client, MockServer& server)
    {
        client.setNetworkAccessManager(&server);
        client.setApiBase(server.expectedApiBase());
        client.setAccessToken(QStringLiteral("token"));
    }

private Q_SLOTS:
    void theStateIsReadFieldByField()
    {
        const auto s = BackupState::fromJson(obj(
            R"({"enabled":true,"frequency":"weekly","folder":"Aloha Social/Backups","keep":4,)"
            R"("last_backup_at":"2026-12-12T03:00:00Z","next_backup_at":"2026-12-19T03:00:00.000Z",)"
            R"("last_error":null,"running":false})"));
        QVERIFY(s.has_value());
        QVERIFY(s->enabled);
        QCOMPARE(s->frequency, QStringLiteral("weekly"));
        QCOMPARE(s->folder, QStringLiteral("Aloha Social/Backups"));
        QCOMPARE(s->keep, 4);
        QCOMPARE(s->lastBackupAt, QDateTime(QDate(2026, 12, 12), QTime(3, 0), QTimeZone::UTC));
        QVERIFY(s->nextBackupAt.isValid());
        QVERIFY(s->lastError.isEmpty());
        QVERIFY(!s->running);
    }

    void oneValueItCannotReadCostsThatValueOnly()
    {
        const auto s = BackupState::fromJson(obj(
            R"({"enabled":false,"frequency":"hourly","keep":-3,"last_backup_at":"soon","last_error":"  Disk full "})"));
        QVERIFY(s.has_value());
        QCOMPARE(s->frequency, QStringLiteral("daily"));
        QCOMPARE(s->keep, 0);
        QVERIFY(!s->lastBackupAt.isValid());
        QCOMPARE(s->lastError, QStringLiteral("Disk full"));
    }

    void anAnswerWithoutEnabledIsNoBackup()
    {
        QVERIFY(!BackupState::fromJson(obj(R"({"error":"Record not found"})")).has_value());
        QVERIFY(!BackupState::fromJson(QJsonObject{}).has_value());
    }

    void aNextcloudSocialServerShowsItsBackup()
    {
        MockServer server(MockServer::Flavour::NextcloudRewritten);
        ApiClient client;
        connect(client, server);
        AccountBackup backup;
        backup.setClient(&client);
        QTRY_VERIFY(backup.available());
        QVERIFY(backup.enabled());
        QCOMPARE(backup.frequency(), QStringLiteral("weekly"));
        QCOMPARE(backup.keep(), 4);
        QVERIFY(backup.lastBackupAt().isValid());
    }

    void aServerWithoutBackupsShowsNothing()
    {
        MockServer server(MockServer::Flavour::Mastodon43);
        ApiClient client;
        connect(client, server);
        AccountBackup backup;
        backup.setClient(&client);
        QTRY_COMPARE(server.requestsTo("GET", QStringLiteral("/api/v1/social/backup")).size(), 1);
        QTest::qWait(50);
        QVERIFY(!backup.available());
    }

    void theChoicesAreSentAsTheyChange()
    {
        MockServer server(MockServer::Flavour::NextcloudRewritten);
        ApiClient client;
        connect(client, server);
        AccountBackup backup;
        backup.setClient(&client);
        QTRY_VERIFY(backup.available());

        backup.setEnabled(false);
        QTRY_COMPARE(server.requestsTo("PATCH", QStringLiteral("/api/v1/social/backup")).size(), 1);
        QCOMPARE(QJsonDocument::fromJson(server.requestsTo("PATCH", QStringLiteral("/api/v1/social/backup")).front().body).object(),
                 obj(R"({"enabled":false})"));

        backup.setFrequency(QStringLiteral("hourly"));   // not a choice: not sent
        backup.setFrequency(QStringLiteral("daily"));
        QTRY_COMPARE(server.requestsTo("PATCH", QStringLiteral("/api/v1/social/backup")).size(), 2);
        QCOMPARE(QJsonDocument::fromJson(server.requestsTo("PATCH", QStringLiteral("/api/v1/social/backup")).at(1).body).object(),
                 obj(R"({"frequency":"daily"})"));

        backup.runNow();
        QTRY_COMPARE(server.requestsTo("POST", QStringLiteral("/api/v1/social/backup/run")).size(), 1);
    }

    void noAccountAsksNothing()
    {
        AccountBackup backup;
        QSignalSpy changed(&backup, &AccountBackup::changed);
        backup.setClient(nullptr);
        backup.refresh();
        backup.runNow();
        QVERIFY(!backup.available());
        QCOMPARE(changed.count(), 0);
    }
};

QTEST_GUILESS_MAIN(AccountBackupTest)
#include "tst_AccountBackup.moc"

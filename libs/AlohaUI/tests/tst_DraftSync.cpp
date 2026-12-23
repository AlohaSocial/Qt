// SPDX-License-Identifier: GPL-3.0-or-later
// G104 — drafts between two devices and the Nextcloud in the middle. Each
// "device" is its own database and ledger against one folder; the other one
// is often the Apple app, whose files are written here as it writes them.

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include "aloha/network/testing/MockServer.h"
#include "aloha/store/AccountRepository.h"
#include "aloha/store/Database.h"
#include "aloha/ui/DraftSync.h"

using namespace aloha;
using namespace aloha::ui;
using network::testing::MockServer;

namespace {

const QString kId = QStringLiteral("0b7c2f4e-6a51-4d0e-9f53-0d9f1f3a7c11");
const QString kPath = QStringLiteral("Aloha Social/Drafts/0B7C2F4E-6A51-4D0E-9F53-0D9F1F3A7C11.json");

struct Device {
    explicit Device(const QString& file, MockServer* server) : db(file), sync(server)
    {
        if (!db.open()) {
            qFatal("no database");
        }
        store::AccountRepository accounts(db);
        for (const char* name : {"alice", "bob"}) {
            store::StoredAccount a;
            a.instanceHost = QStringLiteral("cloud.example");
            a.apiBase = QUrl(QStringLiteral("https://cloud.example/"));
            a.handle = QString::fromLatin1(name) + QStringLiteral("@cloud.example");
            a.serverAccountId = QString::fromLatin1(name);
            const QString id = accounts.upsert(a);
            (qstrcmp(name, "alice") == 0 ? account : other) = id;
        }
        drafts = std::make_unique<store::DraftRepository>(db);
        sync.setDelay(1);
        sync.setOpenDraft([this] { return open; });
    }
    void start(const QString& who = {}, const QByteArray& login = "alice:app-password")
    {
        sync.setAccount(who.isEmpty() ? account : who, drafts.get(), [login](const QString& path) {
            QNetworkRequest r(QUrl(QStringLiteral("https://cloud.example/remote.php/dav/files/alice/") + path));
            r.setRawHeader("Authorization", "Basic " + login.toBase64());
            return r;
        });
    }
    store::Draft write(const QString& id, const QString& text)
    {
        store::Draft d = drafts->get(id).value_or(store::Draft());
        d.id = id;
        d.accountId = account;
        d.body = text;
        drafts->save(d);
        return *drafts->get(id);
    }
    [[nodiscard]] QStringList texts() const
    {
        QStringList out;
        for (const store::Draft& d : drafts->drafts(account)) {
            out.append(d.body);
        }
        out.sort();
        return out;
    }

    store::Database db;
    QString account;
    QString other;
    QString open;
    std::unique_ptr<store::DraftRepository> drafts;
    DraftSync sync;
};

/// As the Apple app's DraftSyncFile encodes it.
QByteArray fromApple(const QString& text, const QDateTime& at, QJsonObject more = {})
{
    more[u"text"] = text;
    if (!more.contains(u"visibility")) {
        more[u"visibility"] = QStringLiteral("public");
    }
    more[u"idempotencyKey"] = QStringLiteral("APPLE-KEY");
    return QJsonDocument(QJsonObject{{QStringLiteral("format"), 1}, {QStringLiteral("id"), kId.toUpper()},
                                     {QStringLiteral("updatedAt"), at.toUTC().toString(Qt::ISODateWithMs)},
                                     {QStringLiteral("draft"), more}}).toJson();
}

}  // namespace

class TestDraftSync : public QObject {
    Q_OBJECT

private:
    std::unique_ptr<QTemporaryDir> dir_;
    std::unique_ptr<MockServer> server_;
    std::unique_ptr<Device> a_;
    std::unique_ptr<Device> b_;

    static void settle(Device& d)
    {
        QTRY_VERIFY(!d.sync.running());
        QTest::qWait(10);   // anything it set off itself
        QTRY_VERIFY(!d.sync.running());
    }
    static void syncNow(Device& d)
    {
        settle(d);
        d.sync.sync();
        settle(d);
        QCOMPARE(d.sync.error(), QString());
    }
    [[nodiscard]] QJsonObject file(const QString& path = kPath) const
    {
        return QJsonDocument::fromJson(server_->files().value(path)).object();
    }
    void makeFolder() { server_->folders() = {QStringLiteral("Aloha Social"), QStringLiteral("Aloha Social/Drafts")}; }

private Q_SLOTS:
    void initTestCase() { QStandardPaths::setTestModeEnabled(true); }
    void init()
    {
        dir_ = std::make_unique<QTemporaryDir>();
        QCoreApplication::setOrganizationName(QStringLiteral("AlohaTests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_AlohaDraftSync"));
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir_->path());
        QSettings().clear();
        server_ = std::make_unique<MockServer>(MockServer::Flavour::NextcloudRewritten);
        a_ = std::make_unique<Device>(dir_->filePath(QStringLiteral("a.db")), server_.get());
        b_ = std::make_unique<Device>(dir_->filePath(QStringLiteral("b.db")), server_.get());
        // Two devices share this process' settings: the ledgers are told
        // apart by the account's id, which each database made for itself.
        QVERIFY(a_->account != b_->account);
    }
    void cleanup()
    {
        a_.reset();
        b_.reset();
        server_.reset();
    }

    void aDraftReachesTheOtherDeviceWhole()
    {
        store::Draft d;
        d.id = kId;
        d.accountId = a_->account;
        d.body = QStringLiteral("Half a thought");
        d.spoilerText = QStringLiteral("Food");
        d.visibility = QStringLiteral("unlisted");
        d.inReplyToId = QStringLiteral("77");
        d.mediaJson = QStringLiteral("[{\"id\":\"501\",\"url\":\"https://cloud.example/p.jpg\",\"description\":\"A cat\"}]");
        d.pollJson = QStringLiteral("{\"options\":[\"Yes\",\"No\"],\"multiple\":true,\"expires_in\":3600}");
        d.scheduledAt = QDateTime::fromSecsSinceEpoch(1800000000, QTimeZone::UTC);
        d.idempotencyKey = QStringLiteral("key-1");
        d.extra = {{QStringLiteral("language"), QStringLiteral("de")}, {QStringLiteral("sensitive"), true},
                   {QStringLiteral("threadParts"), QJsonArray{QStringLiteral("And another")}},
                   {QStringLiteral("replyToHandle"), QStringLiteral("@bob")}};
        QVERIFY(a_->drafts->save(d));
        a_->start();
        settle(*a_);
        QCOMPARE(a_->sync.error(), QString());

        // The file is the Apple app's own format, field by field.
        const QJsonObject content = file().value(u"draft").toObject();
        QCOMPARE(file().value(u"format").toInt(), 1);
        QCOMPARE(file().value(u"id").toString(), kId.toUpper());
        QCOMPARE(content.value(u"text").toString(), d.body);
        QCOMPARE(content.value(u"spoilerText").toString(), d.spoilerText);
        QCOMPARE(content.value(u"inReplyToID").toString(), d.inReplyToId);
        QCOMPARE(content.value(u"uploadedMediaIDs").toArray(), (QJsonArray{QStringLiteral("501")}));
        QCOMPARE(content.value(u"pollOptions").toArray().size(), 2);
        QCOMPARE(content.value(u"pollExpiresIn").toInt(), 3600);
        QVERIFY(content.value(u"scheduledAt").toString().endsWith(u'Z'));
        QCOMPARE(content.value(u"threadSegments").toArray(), QJsonArray{QStringLiteral("And another")});

        b_->start();
        settle(*b_);
        const auto there = b_->drafts->get(kId);
        QVERIFY(there);
        QCOMPARE(there->accountId, b_->account);
        QCOMPARE(there->body, d.body);
        QCOMPARE(there->visibility, d.visibility);
        QCOMPARE(QJsonDocument::fromJson(there->mediaJson.toUtf8()), QJsonDocument::fromJson(d.mediaJson.toUtf8()));
        QCOMPARE(QJsonDocument::fromJson(there->pollJson.toUtf8()), QJsonDocument::fromJson(d.pollJson.toUtf8()));
        QCOMPARE(there->scheduledAt, d.scheduledAt);
        QCOMPARE(there->idempotencyKey, d.idempotencyKey);
        QCOMPARE(there->extra.value(u"replyToHandle").toString(), QStringLiteral("@bob"));
        QCOMPARE(there->updatedAt, a_->drafts->get(kId)->updatedAt);
    }

    void aSentDraftDoesNotComeBack()
    {
        a_->write(kId, QStringLiteral("To be sent"));
        a_->start();
        settle(*a_);
        b_->start();
        settle(*b_);
        QCOMPARE(b_->texts(), QStringList{QStringLiteral("To be sent")});

        a_->drafts->remove(kId);
        syncNow(*a_);
        QVERIFY(file().contains(u"deletedAt"));
        QVERIFY(!file().contains(u"draft"));
        syncNow(*a_);
        QVERIFY(a_->texts().isEmpty());
        syncNow(*b_);
        QVERIFY(b_->texts().isEmpty());
    }

    void anOlderDraftDoesNotReplaceANewerOne()
    {
        a_->write(kId, QStringLiteral("First"));
        a_->start();
        settle(*a_);
        b_->start();
        settle(*b_);
        QTest::qWait(3);
        b_->write(kId, QStringLiteral("Second"));
        syncNow(*b_);
        // Device A only knows the first, and has changed nothing.
        syncNow(*a_);
        QCOMPARE(a_->texts(), QStringList{QStringLiteral("Second")});
        QCOMPARE(file().value(u"draft").toObject().value(u"text").toString(), QStringLiteral("Second"));
    }

    void bothEditedKeepsBoth()
    {
        a_->write(kId, QStringLiteral("Start"));
        a_->start();
        settle(*a_);
        b_->start();
        settle(*b_);
        b_->sync.setDelay(100000);
        QTest::qWait(3);
        b_->write(kId, QStringLiteral("Bus version"));
        QTest::qWait(3);
        a_->write(kId, QStringLiteral("Desk version"));
        syncNow(*a_);
        syncNow(*b_);
        const QStringList both{QStringLiteral("Bus version"), QStringLiteral("Desk version")};
        QCOMPARE(b_->texts(), both);
        syncNow(*a_);
        QCOMPARE(a_->texts(), both);
        QCOMPARE(a_->drafts->get(kId)->body, QStringLiteral("Desk version"));
        for (const store::Draft& d : a_->drafts->drafts(a_->account)) {
            QCOMPARE(d.extra.value(u"conflictCopy").toBool(), d.id != kId);
        }
        // And there it ends: nothing left to say.
        const auto puts = server_->requestsTo("PUT", QStringLiteral(".json")).size();
        syncNow(*a_);
        syncNow(*b_);
        QCOMPARE(server_->requestsTo("PUT", QStringLiteral(".json")).size(), puts);
    }

    void anEditOutweighsADeletion()
    {
        a_->write(kId, QStringLiteral("Start"));
        a_->start();
        settle(*a_);
        b_->start();
        settle(*b_);
        QTest::qWait(3);
        b_->sync.setDelay(100000);
        b_->write(kId, QStringLiteral("Still wanted"));
        a_->drafts->remove(kId);
        syncNow(*a_);
        syncNow(*b_);
        syncNow(*a_);
        QCOMPARE(a_->texts(), QStringList{QStringLiteral("Still wanted")});
    }

    void whatOnlyTheAppleAppKnowsSurvivesAnEditHere()
    {
        makeFolder();
        server_->files()[kPath] = fromApple(QStringLiteral("From the phone"), QDateTime::currentDateTimeUtc().addSecs(-60),
                                            {{QStringLiteral("placeName"), QStringLiteral("Harbour")},
                                             {QStringLiteral("quotedID"), QStringLiteral("9")},
                                             {QStringLiteral("attachmentsLeftOnDevice"), 2}});
        a_->start();
        settle(*a_);
        QCOMPARE(a_->texts(), QStringList{QStringLiteral("From the phone")});
        QCOMPARE(a_->drafts->get(kId)->extra.value(u"attachmentsLeft").toInt(), 2);
        // The composer writes `extra` anew from what it holds.
        store::Draft d = *a_->drafts->get(kId);
        d.body += QStringLiteral(", and the desk");
        d.extra = {{QStringLiteral("language"), QStringLiteral("en")}};
        a_->drafts->save(d);
        syncNow(*a_);
        const QJsonObject content = file().value(u"draft").toObject();
        QCOMPARE(content.value(u"text").toString(), QStringLiteral("From the phone, and the desk"));
        QCOMPARE(content.value(u"placeName").toString(), QStringLiteral("Harbour"));
        QCOMPARE(content.value(u"quotedID").toString(), QStringLiteral("9"));
        QCOMPARE(content.value(u"idempotencyKey").toString(), QStringLiteral("APPLE-KEY"));
    }

    void anUnknownAudienceIsNeverWidened()
    {
        makeFolder();
        server_->files()[kPath] = fromApple(QStringLiteral("Quiet"), QDateTime::currentDateTimeUtc(),
                                            {{QStringLiteral("visibility"), QStringLiteral("__unknown")}});
        a_->start();
        settle(*a_);
        QCOMPARE(a_->drafts->get(kId)->visibility, QStringLiteral("private"));
    }

    void aFileThatIsNotOursIsLeftAlone()
    {
        makeFolder();
        const QByteArray newer = fromApple(QStringLiteral("x"), QDateTime::currentDateTimeUtc()).replace("\"format\": 1", "\"format\": 2");
        const QString note = QStringLiteral("Aloha Social/Drafts/Shopping.json");
        server_->files()[kPath] = newer;
        server_->files()[note] = "{}";
        a_->write(kId, QStringLiteral("Mine"));
        a_->start();
        settle(*a_);
        QCOMPARE(server_->files().value(kPath), newer);
        QCOMPARE(server_->files().value(note), QByteArray("{}"));
        QCOMPARE(a_->texts(), QStringList{QStringLiteral("Mine")});
    }

    void theDraftBeingWrittenIsLeftAlone()
    {
        a_->write(kId, QStringLiteral("Typing"));
        a_->open = kId;
        a_->start();
        settle(*a_);
        QVERIFY(server_->files().isEmpty());
        a_->open.clear();
        syncNow(*a_);
        QVERIFY(server_->files().contains(kPath));
    }

    void anotherAccountNeverGetsWhatWasOnItsWay()
    {
        makeFolder();
        server_->files()[kPath] = fromApple(QStringLiteral("Alice's"), QDateTime::currentDateTimeUtc());
        a_->start();
        QTRY_VERIFY(!server_->requestsTo("GET", QStringLiteral(".json")).isEmpty());
        a_->sync.setAccount(a_->other, a_->drafts.get(), [](const QString& path) {
            return QNetworkRequest(QUrl(QStringLiteral("https://cloud.example/remote.php/dav/files/bob/") + path));
        });
        settle(*a_);
        QVERIFY(a_->drafts->drafts(a_->other).isEmpty());
        QVERIFY(a_->drafts->drafts(a_->account).isEmpty());
    }

    void anUnreadableFolderDeletesNothing()
    {
        a_->write(kId, QStringLiteral("Safe"));
        a_->start();
        settle(*a_);
        a_->start({}, "alice:wrong");
        settle(*a_);
        QVERIFY(a_->sync.error().contains(QStringLiteral("expired")));
        QCOMPARE(a_->texts(), QStringList{QStringLiteral("Safe")});
        a_->start();
        settle(*a_);
        QCOMPARE(a_->sync.error(), QString());
        QCOMPARE(a_->texts(), QStringList{QStringLiteral("Safe")});
        QVERIFY(!file().contains(u"deletedAt"));
    }

    void theFilesOfTheEarlierFormatAreWrittenAnew()
    {
        makeFolder();
        const QString earlier = QStringLiteral("Aloha Social/Drafts/") + kId + QStringLiteral(".json");
        server_->files()[earlier] = QJsonDocument(QJsonObject{
            {QStringLiteral("id"), kId}, {QStringLiteral("body"), QStringLiteral("From before")},
            {QStringLiteral("visibility"), QStringLiteral("private")},
            {QStringLiteral("updated_at"), QStringLiteral("2026-12-01T10:00:00.000Z")}}).toJson();
        a_->start();
        settle(*a_);
        QCOMPARE(a_->texts(), QStringList{QStringLiteral("From before")});
        QVERIFY(!server_->files().contains(earlier));
        QCOMPARE(file().value(u"draft").toObject().value(u"visibility").toString(), QStringLiteral("private"));
    }
};

QTEST_GUILESS_MAIN(TestDraftSync)
#include "tst_DraftSync.moc"

// SPDX-License-Identifier: GPL-3.0-or-later
// Writing and sending posts against MockServer: threads, drafts and the
// outbox, several accounts, replies, attachments, edits, conversations and
// shorts. As in tst_Session, nothing reaches the person's own keychain,
// settings, cache, clipboard or browser.

#include <QDir>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimeZone>
#include <QTest>
#include <QUrlQuery>

#include "aloha/network/testing/MockServer.h"
#include "aloha/platform/CredentialStore.h"
#include "aloha/store/AccountRepository.h"
#include "aloha/store/Database.h"
#include "aloha/ui/ComposerController.h"
#include "aloha/ui/NotificationModel.h"
#include "aloha/ui/PrivateMedia.h"
#include "aloha/ui/SessionController.h"
#include "aloha/ui/SettingsController.h"
#include "aloha/ui/ThreadModel.h"
#include "aloha/ui/TimelineModel.h"

using namespace aloha;
using namespace aloha::ui;
using network::testing::MockServer;

namespace {
const QString kHost = QStringLiteral("cloud.example");
const QString kAlice = QStringLiteral("alice-token");
const QString kBea = QStringLiteral("bea-token");
const QString kStatuses = QStringLiteral("/api/v1/statuses");
}  // namespace

class TestPosting : public QObject {
    Q_OBJECT

private:
    QTemporaryDir dir_;
    std::unique_ptr<platform::MemoryCredentialStore> credentials_;
    std::unique_ptr<MockServer> server_;
    std::unique_ptr<TimelineModel> timeline_;
    std::unique_ptr<ThreadModel> thread_;
    std::unique_ptr<ComposerController> composer_;
    std::unique_ptr<NotificationModel> notifications_;
    std::unique_ptr<SessionController> session_;
    QString alice_;
    QString bea_;
    /// The accounts are on a Mastodon server instead of a Nextcloud.
    bool mastodon_ = false;
    bool stories_ = false;

    static void removeCache()
    {
        const QString path = store::Database::defaultFilePath();
        for (const QString& suffix : {QString(), QStringLiteral("-wal"), QStringLiteral("-shm")}) {
            QFile::remove(path + suffix);
        }
    }

    QString seed(const QString& name, const QString& serverId, const QString& token)
    {
        store::Database db(store::Database::defaultFilePath());
        if (!db.open()) {
            return {};
        }
        store::AccountRepository accounts(db);
        store::StoredAccount a;
        a.instanceHost = kHost;
        a.apiBase = QUrl(QStringLiteral("https://cloud.example/"));
        a.handle = name + QStringLiteral("@cloud.example");
        a.displayName = name;
        a.serverAccountId = serverId;
        a.sortIndex = serverId.toInt();
        a.capabilities.apiBase = a.apiBase;
        a.capabilities.onlyVideoFilter = !mastodon_;
        a.capabilities.softwareName = mastodon_ ? QStringLiteral("mastodon")
                                                : QStringLiteral("Nextcloud Social");
        a.capabilities.stories = stories_;
        const QString id = accounts.upsert(a);
        credentials_->store(QString::fromLatin1(platform::CredentialStore::kTokenService), id, token);
        server_->setAccountForToken(token, serverId, name);
        return id;
    }

    void start()
    {
        timeline_ = std::make_unique<TimelineModel>();
        thread_ = std::make_unique<ThreadModel>();
        composer_ = std::make_unique<ComposerController>();
        notifications_ = std::make_unique<NotificationModel>();
        session_ = std::make_unique<SessionController>(timeline_.get(), thread_.get(), composer_.get(),
                                                       notifications_.get(), nullptr, server_.get());
        session_->setExternalUrlOpener([](const QUrl&) {});
        QTRY_COMPARE(timeline_->rowCount(), 20);
        server_->clearLog();
    }

    void startSignedIn()
    {
        alice_ = seed(QStringLiteral("alice"), QStringLiteral("1"), kAlice);
        QSettings().setValue(QStringLiteral("session/lastAccountId"), alice_);
        start();
    }

    void startWithTwoAccounts()
    {
        bea_ = seed(QStringLiteral("bea"), QStringLiteral("5"), kBea);
        startSignedIn();
    }

    [[nodiscard]] QList<MockServer::LoggedRequest> creates() const
    {
        return server_->requestsTo("POST", kStatuses);
    }

    /// Posts with no network, so that what is written waits in the outbox.
    void queueCurrent()
    {
        server_->setOffline(true);
        QSignalSpy queued(composer_.get(), &ComposerController::queued);
        composer_->post();
        QTRY_COMPARE(queued.count(), 1);
        server_->setOffline(false);
        server_->clearLog();
    }

    /// A small picture in a file.
    [[nodiscard]] QUrl picture(const QString& name = QStringLiteral("beach.png")) const
    {
        QImage image(8, 8, QImage::Format_RGB32);
        image.fill(Qt::blue);
        const QString path = dir_.filePath(name);
        image.save(path);
        return QUrl::fromLocalFile(path);
    }

    void writeThread(const QStringList& parts)
    {
        composer_->setBody(parts.first());
        for (qsizetype i = 1; i < parts.size(); ++i) {
            composer_->addThreadPart();
            composer_->setThreadPart(static_cast<int>(i) - 1, parts.at(i));
        }
    }

private slots:
    void initTestCase()
    {
        QVERIFY(dir_.isValid());
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("AlohaTests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_AlohaPosting"));
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir_.path());
    }

    void init()
    {
        removeCache();
        mastodon_ = false;
        stories_ = false;
        QSettings().clear();
        credentials_ = std::make_unique<platform::MemoryCredentialStore>();
        platform::CredentialStore::setOverride(credentials_.get());
        server_ = std::make_unique<MockServer>(MockServer::Flavour::NextcloudRewritten);
    }

    void cleanup()
    {
        session_.reset();
        composer_.reset();
        thread_.reset();
        notifications_.reset();
        timeline_.reset();
        server_.reset();
        platform::CredentialStore::setOverride(nullptr);
        credentials_.reset();
        removeCache();
    }

    // ---- Threads and the outbox ----------------------------------------------

    void aThreadWrittenOfflineIsSentAsAThread()
    {
        startSignedIn();
        writeThread({QStringLiteral("One"), QStringLiteral("Two"), QStringLiteral("Three")});
        queueCurrent();
        QSignalSpy sent(composer_.get(), &ComposerController::outboxSent);
        composer_->sendOutbox();
        QTRY_COMPARE(sent.count(), 1);
        const auto posts = server_->sentPosts();
        QCOMPARE(posts.size(), 3);
        QCOMPARE(posts.at(0).value(u"status").toString(), QStringLiteral("One\n\n1/3"));
        QCOMPARE(posts.at(2).value(u"status").toString(), QStringLiteral("Three\n\n3/3"));
        QCOMPARE(posts.at(1).value(u"in_reply_to_id").toString(), QStringLiteral("9999"));
        QCOMPARE(posts.at(2).value(u"in_reply_to_id").toString(), QStringLiteral("10000"));
        QCOMPARE(composer_->drafts().size(), 0);
    }

    void aWaitingThreadGoesOnWhereItStopped()
    {
        startSignedIn();
        writeThread({QStringLiteral("One"), QStringLiteral("Two"), QStringLiteral("Three")});
        queueCurrent();
        // The first part arrives, then the network goes again.
        server_->answerNext("POST", kStatuses, 200, R"({"id":"41"})");
        server_->answerNext("POST", kStatuses, 0);
        composer_->sendOutbox();
        QTRY_COMPARE(creates().size(), 2);
        QTest::qWait(50);
        QCOMPARE(composer_->outboxCount(), 1);
        const QByteArray interrupted = creates().at(1).idempotencyKey;
        server_->clearLog();

        QSignalSpy sent(composer_.get(), &ComposerController::outboxSent);
        composer_->sendOutbox();
        QTRY_COMPARE(sent.count(), 1);
        const auto posts = server_->sentPosts();
        QCOMPARE(posts.size(), 2);
        QCOMPARE(posts.at(0).value(u"status").toString(), QStringLiteral("Two\n\n2/3"));
        QCOMPARE(posts.at(0).value(u"in_reply_to_id").toString(), QStringLiteral("41"));
        // The same part again keeps its key: had it arrived, it is not doubled.
        QCOMPARE(creates().at(0).idempotencyKey, interrupted);
        QCOMPARE(composer_->drafts().size(), 0);
    }

    void aWaitingPostSaysEverythingTheComposerSaid()
    {
        startSignedIn();
        composer_->quote(QStringLiteral("7"), QStringLiteral("Bob"), QStringLiteral("text"));
        composer_->setBody(QStringLiteral("Look at this"));
        composer_->setQuotePolicy(QStringLiteral("followers"));
        composer_->setReplyPolicy(QStringLiteral("mentioned"));
        composer_->setAiGenerated(true);
        composer_->setPlace({{QStringLiteral("id"), 12}, {QStringLiteral("name"), QStringLiteral("Hilo")}});
        composer_->setPostAs(QStringLiteral("team@cloud.example"));
        const QJsonObject written = composer_->buildPayload();
        QVERIFY(written.contains(u"post_as"));
        // The mark is a hashtag; the server has no field for it.
        QVERIFY(written.value(u"status").toString().endsWith(QLatin1String("#AIgenerated")));
        QVERIFY(!written.contains(u"ai_generated"));
        queueCurrent();
        // Opened again, the composer has it all …
        composer_->openDraft(composer_->drafts().first().toMap().value(QStringLiteral("id")).toString());
        QCOMPARE(composer_->buildPayload(), written);
        QCOMPARE(composer_->quoting().value(QStringLiteral("authorName")).toString(), QStringLiteral("Bob"));
        // … and so does what is sent.
        queueCurrent();
        composer_->sendOutbox();
        QTRY_COMPARE(server_->sentPosts().size(), 1);
        QCOMPARE(server_->sentPosts().first(), written);
    }

    void aTeamsPostIsNeverScheduled()
    {
        startSignedIn();
        composer_->setBody(QStringLiteral("From all of us"));
        composer_->setPostAs(QStringLiteral("team@cloud.example"));
        QVERIFY(composer_->canPost());
        composer_->setScheduledAt(QDateTime::currentDateTimeUtc().addDays(1));
        QVERIFY(!composer_->canPost());
    }

    void theRestOfAThreadHasAKeyOfItsOwn()
    {
        startSignedIn();
        writeThread({QStringLiteral("One"), QStringLiteral("Two")});
        server_->answerNext("POST", kStatuses, 200, R"({"id":"41"})");
        server_->answerNext("POST", kStatuses, 422, R"({"error":"No"})");
        composer_->post();
        QTRY_VERIFY(!composer_->posting() && composer_->body() == QLatin1String("Two"));
        QVERIFY(composer_->error().contains(QLatin1String("Posted 1 of 2")));
        composer_->setBody(QStringLiteral("Two, mended"));
        composer_->post();
        QTRY_COMPARE(creates().size(), 3);
        QVERIFY(creates().at(2).idempotencyKey != creates().at(0).idempotencyKey);
        QVERIFY(creates().at(2).idempotencyKey != creates().at(1).idempotencyKey);
        QCOMPARE(server_->sentPosts().at(2).value(u"in_reply_to_id").toString(), QStringLiteral("41"));
        QCOMPARE(server_->sentPosts().at(2).value(u"status").toString(), QStringLiteral("Two, mended\n\n2/2"));
    }

    void everyChoiceMakesAnotherPost()
    {
        // The key covers the whole post, not only its words: with the old
        // key the server would answer with the post as it was before.
        startSignedIn();
        composer_->setBody(QStringLiteral("One"));
        server_->answerNext("POST", kStatuses, 500, "{}", 9);
        const QList<std::function<void()>> choices{
            [] {},
            [this] { composer_->setVisibility(QStringLiteral("unlisted")); },
            [this] { composer_->setSensitive(true); },
            [this] { composer_->setLanguage(QStringLiteral("fr")); },
            [this] { composer_->setReplyPolicy(QStringLiteral("nobody")); },
            [this] { composer_->setPostAs(QStringLiteral("team@cloud.example")); }};
        QSet<QByteArray> keys;
        for (const auto& choose : choices) {
            choose();
            const qsizetype before = creates().size();
            composer_->post();
            QTRY_VERIFY(creates().size() == before + 1 && !composer_->posting());
            keys.insert(creates().last().idempotencyKey);
        }
        QCOMPARE(keys.size(), choices.size());
        // Nothing changed: the same key.
        composer_->post();
        QTRY_COMPARE(creates().size(), choices.size() + 1);
        QCOMPARE(creates().last().idempotencyKey, creates().at(creates().size() - 2).idempotencyKey);
    }

    void aPostHeldForReviewIsNotSentAgain()
    {
        startSignedIn();
        const QByteArray held =
            R"({"error":"This post is waiting for a moderator.","held_for_review":true})";
        composer_->setBody(QStringLiteral("My first post"));
        QSignalSpy said(composer_.get(), &ComposerController::held);
        server_->answerNext("POST", kStatuses, 422, held);
        composer_->post();
        QTRY_COMPARE(said.count(), 1);
        QVERIFY(said.first().first().toString().contains(QLatin1String("moderator")));
        QCOMPARE(composer_->drafts().size(), 0);
        QVERIFY(composer_->body().isEmpty());

        composer_->setBody(QStringLiteral("My second post"));
        queueCurrent();
        server_->answerNext("POST", kStatuses, 422, held);
        composer_->sendOutbox();
        QTRY_COMPARE(composer_->drafts().size(), 0);
        QCOMPARE(creates().size(), 1);
    }

    void aServerThatIsBusyKeepsTheOutbox()
    {
        startSignedIn();
        composer_->setBody(QStringLiteral("Later, then"));
        queueCurrent();
        server_->answerNext("POST", kStatuses, 503);
        composer_->sendOutbox();
        QTRY_COMPARE(creates().size(), 1);
        QTest::qWait(50);
        QCOMPARE(composer_->outboxCount(), 1);
        composer_->sendOutbox();
        QTRY_COMPARE(composer_->outboxCount(), 0);
    }

    // ---- Several accounts ------------------------------------------------------

    void whatIsBeingWrittenStaysWithItsAuthor()
    {
        startWithTwoAccounts();
        composer_->replyTo(QStringLiteral("7"), QStringLiteral("@bob@other.example"),
                           QStringLiteral("text"), QStringLiteral("public"));
        composer_->setBody(QStringLiteral("Alice's answer"));
        session_->switchAccount(bea_);
        QVERIFY(!composer_->authorIsShown());
        QCOMPARE(composer_->author().value(QStringLiteral("handle")).toString(),
                 QStringLiteral("alice@cloud.example"));
        QCOMPARE(composer_->body(), QStringLiteral("Alice's answer"));
        server_->clearLog();
        composer_->post();
        QTRY_COMPARE(creates().size(), 1);
        QCOMPARE(creates().first().authorization, QByteArray("Bearer ") + kAlice.toUtf8());
        // Posted: the next one is Bea's.
        QTRY_VERIFY(composer_->authorIsShown());
        composer_->setBody(QStringLiteral("Bea's own"));
        composer_->post();
        QTRY_COMPARE(creates().size(), 2);
        QCOMPARE(creates().last().authorization, QByteArray("Bearer ") + kBea.toUtf8());
        QVERIFY(!server_->sentPosts().last().contains(u"in_reply_to_id"));
    }

    void anEmptyComposerBelongsToWhoeverIsShown()
    {
        startWithTwoAccounts();
        session_->switchAccount(bea_);
        QVERIFY(composer_->authorIsShown());
        composer_->setBody(QStringLiteral("Hello"));
        composer_->saveDraft();
        QCOMPARE(composer_->drafts().size(), 1);
        session_->switchAccount(alice_);
        QCOMPARE(composer_->drafts().size(), 0);
    }

    void aThreadUnderWayStaysWithItsAuthor()
    {
        startWithTwoAccounts();
        writeThread({QStringLiteral("One"), QStringLiteral("Two"), QStringLiteral("Three")});
        composer_->post();
        session_->switchAccount(bea_);
        QTRY_COMPARE(creates().size(), 3);
        for (const auto& r : creates()) {
            QCOMPARE(r.authorization, QByteArray("Bearer ") + kAlice.toUtf8());
        }
    }

    void everyAccountsOutboxGoesOutAsItself()
    {
        startWithTwoAccounts();
        composer_->setBody(QStringLiteral("From Alice"));
        queueCurrent();
        // Alice's server turns hers away; Bea's is not held up by that.
        server_->answerNext("POST", kStatuses, 503);
        composer_->sendOutbox();
        QTRY_COMPARE(creates().size(), 1);
        QTest::qWait(30);
        QCOMPARE(composer_->outboxCount(), 1);
        server_->answerNext("POST", kStatuses, 503);
        session_->switchAccount(bea_);
        QTRY_COMPARE(creates().size(), 2);
        QTest::qWait(30);
        composer_->setBody(QStringLiteral("From Bea"));
        queueCurrent();
        QSignalSpy sent(composer_.get(), &ComposerController::outboxSent);
        composer_->sendOutbox();
        QTRY_COMPARE(sent.count(), 2);
        QHash<QString, QByteArray> as;
        const auto posts = server_->sentPosts();
        for (qsizetype i = 0; i < posts.size(); ++i) {
            as.insert(posts.at(i).value(u"status").toString(), creates().at(i).authorization);
        }
        QCOMPARE(as.value(QStringLiteral("From Alice")), QByteArray("Bearer ") + kAlice.toUtf8());
        QCOMPARE(as.value(QStringLiteral("From Bea")), QByteArray("Bearer ") + kBea.toUtf8());
    }

    void anUploadStaysWithItsAuthor()
    {
        startWithTwoAccounts();
        composer_->attachments()->attach(picture());
        session_->switchAccount(bea_);
        QTRY_VERIFY(!composer_->attachments()->busy());
        QCOMPARE(composer_->attachments()->readyMediaIds().size(), 1);
        QVERIFY(!composer_->authorIsShown());
        composer_->post();
        QTRY_COMPARE(creates().size(), 1);
        QCOMPARE(creates().first().authorization, QByteArray("Bearer ") + kAlice.toUtf8());
    }

    void signingOutTakesTheOpenPostAlong()
    {
        startWithTwoAccounts();
        composer_->setBody(QStringLiteral("Alice's"));
        session_->switchAccount(bea_);
        session_->removeAccount(alice_);
        QVERIFY(composer_->body().isEmpty());
        QVERIFY(composer_->authorIsShown());
        composer_->setBody(QStringLiteral("Bea's"));
        QVERIFY(composer_->canPost());
    }

    // ---- Replies, and what happens to what was being written -------------------

    void aReplyNamesEverybodyInThePost()
    {
        startSignedIn();
        const QString id = timeline_->statusIdAt(0);
        timeline_->modifyStatus(id, [](models::Status& s) {
            models::Mention me;
            me.id = QStringLiteral("1");
            me.acct = QStringLiteral("alice");
            models::Mention carol;
            carol.id = QStringLiteral("33");
            carol.acct = QStringLiteral("carol@other.example");
            s.mentions = {me, carol};
            s.account.id = QStringLiteral("2");
            s.account.acct = QStringLiteral("bob");
            s.spoilerText = QStringLiteral("Food");
            s.visibilityRaw = QStringLiteral("private");
        });
        session_->reply(id);
        QCOMPARE(composer_->body(), QStringLiteral("@bob @carol@other.example "));
        QVERIFY(composer_->contentWarning());
        QCOMPARE(composer_->spoilerText(), QStringLiteral("Food"));
        QCOMPARE(composer_->visibility(), QStringLiteral("private"));
        QVERIFY(composer_->visibilityClamped());
        composer_->setVisibility(QStringLiteral("direct"));
        QCOMPARE(composer_->visibility(), QStringLiteral("direct"));
        // Never wider than the post, however one gets there.
        composer_->setVisibility(QStringLiteral("public"));
        QCOMPARE(composer_->visibility(), QStringLiteral("private"));
        // Nothing written yet: nothing to keep.
        QVERIFY(!composer_->hasContent());
        composer_->leave();
        QVERIFY(!composer_->replying());
        QCOMPARE(composer_->drafts().size(), 0);
        QCOMPARE(composer_->buildPayload().value(u"visibility").toString(), QStringLiteral("public"));
    }

    void answeringSomethingElseKeepsWhatWasWritten()
    {
        startSignedIn();
        QSignalSpy said(composer_.get(), &ComposerController::notice);
        const QString first = timeline_->statusIdAt(0);
        const QString second = timeline_->statusIdAt(1);
        session_->reply(first);
        composer_->setBody(composer_->body() + QStringLiteral("I think so"));
        const QString text = composer_->body();
        // The same post again goes on with it.
        session_->reply(first);
        QCOMPARE(composer_->body(), text);
        QCOMPARE(said.count(), 0);
        session_->reply(second);
        QVERIFY(!composer_->body().contains(QLatin1String("I think so")));
        QCOMPARE(said.count(), 1);
        QCOMPARE(composer_->drafts().size(), 1);
        composer_->openDraft(composer_->drafts().first().toMap().value(QStringLiteral("id")).toString());
        QCOMPARE(composer_->body(), text);
        QCOMPARE(composer_->buildPayload().value(u"in_reply_to_id").toString(), first);
        // A message, a shared text and a quote do the same.
        QVERIFY(composer_->compose(QStringLiteral("@bob "), QStringLiteral("direct")));
        QCOMPARE(composer_->visibility(), QStringLiteral("direct"));
        QVERIFY(!composer_->replying());
        QCOMPARE(composer_->drafts().size(), 1);
        session_->handleLaunch({QStringLiteral("aloha"), QStringLiteral("--compose"), QStringLiteral("Shared")});
        QCOMPARE(composer_->body(), QStringLiteral("Shared"));
        QCOMPARE(composer_->visibility(), QStringLiteral("public"));
    }

    void aReplyNeverOverwritesAPublishedPost()
    {
        startSignedIn();
        QSignalSpy opened(composer_.get(), &ComposerController::openRequested);
        composer_->beginEdit(QStringLiteral("9"));
        QTRY_COMPARE(opened.count(), 1);
        QVERIFY(!composer_->hasContent());   // nothing changed yet
        composer_->setBody(QStringLiteral("New wording"));
        QVERIFY(composer_->hasContent());
        session_->reply(timeline_->statusIdAt(0));
        QCOMPARE(composer_->mode(), QStringLiteral("new"));
        QCOMPARE(composer_->drafts().size(), 1);
        composer_->setBody(QStringLiteral("An answer"));
        composer_->post();
        QTRY_COMPARE(creates().size(), 1);
        QCOMPARE(server_->requestsTo("PUT", QStringLiteral("/api/v1/statuses/9")).size(), 0);
    }

    void nothingIsReplacedWhileAPostIsBeingSent()
    {
        startSignedIn();
        composer_->setBody(QStringLiteral("On its way"));
        composer_->post();
        QVERIFY(!composer_->compose(QStringLiteral("@bob ")));
        QCOMPARE(composer_->body(), QStringLiteral("On its way"));
        QTRY_COMPARE(creates().size(), 1);
    }

    // ---- Attachments -----------------------------------------------------------

    void aDescriptionTypedDuringTheUploadIsSent()
    {
        startSignedIn();
        AttachmentModel* tray = composer_->attachments();
        tray->attach(picture());
        tray->setDescription(0, QStringLiteral("The beach at 30 C + wind"));
        QTRY_VERIFY(!tray->busy());
        QTRY_COMPARE(server_->requestsTo("PUT", QStringLiteral("/api/v1/media/801")).size(), 1);
        QVERIFY(server_->requestsTo("PUT", QStringLiteral("/api/v1/media/801")).first().body
                    .contains("beach%20at%2030%20C%20%2B%20wind"));
    }

    void aDescriptionIsSavedBeforeThePostGoes()
    {
        startSignedIn();
        AttachmentModel* tray = composer_->attachments();
        tray->attach(picture());
        QTRY_VERIFY(!tray->busy());
        server_->clearLog();
        tray->setDescription(0, QStringLiteral("Lava"));
        composer_->post();   // before the pause in typing that sends it
        QTRY_COMPARE(creates().size(), 1);
        const auto all = server_->requests();
        const auto at = [&all](const QByteArray& method, const QString& path) {
            for (qsizetype i = 0; i < all.size(); ++i) {
                if (all.at(i).method == method && all.at(i).url.path().endsWith(path)) {
                    return i;
                }
            }
            return qsizetype(-1);
        };
        QVERIFY(at("PUT", QStringLiteral("/media/801")) >= 0);
        QVERIFY(at("PUT", QStringLiteral("/media/801")) < at("POST", kStatuses));
    }

    void aDescriptionThatIsRefusedIsSaid()
    {
        startSignedIn();
        AttachmentModel* tray = composer_->attachments();
        tray->attach(picture());
        QTRY_VERIFY(!tray->busy());
        server_->answerNext("PUT", QStringLiteral("/media/801"), 500, R"({"error":"Broken"})");
        tray->setDescription(0, QStringLiteral("Lava"));
        composer_->post();
        QTRY_VERIFY(!composer_->posting());
        QCOMPARE(creates().size(), 0);
        QVERIFY(!composer_->error().isEmpty());
        QVERIFY(!composer_->canPost());
        tray->retry(0);
        QTRY_VERIFY(composer_->canPost());
        composer_->post();
        QTRY_COMPARE(creates().size(), 1);
    }

    void aFailedAttachmentIsNeverLeftOutQuietly()
    {
        startSignedIn();
        AttachmentModel* tray = composer_->attachments();
        server_->answerNext("POST", QStringLiteral("/api/v2/media"), 422, R"({"error":"Too big"})");
        composer_->setBody(QStringLiteral("Look:"));
        tray->attach(picture());
        QTRY_VERIFY(!tray->busy());
        QVERIFY(!composer_->canPost());
        QVERIFY(composer_->blockedReason().contains(QLatin1String("attachment")));
        tray->retry(0);
        QTRY_COMPARE(tray->readyMediaIds().size(), 1);
        QVERIFY(composer_->canPost());
    }

    void aLongVideoIsWaitedFor()
    {
        startSignedIn();
        session_->uploader()->setFirstPollDelay(1);
        AttachmentModel* tray = composer_->attachments();
        const QByteArray working = R"({"id":"801","url":null,"preview_url":null})";
        server_->answerNext("POST", QStringLiteral("/api/v2/media"), 202, working);
        server_->answerNext("GET", QStringLiteral("/api/v1/media/801"), 206, working, 9);
        tray->attach(picture());
        QTRY_COMPARE(server_->requestsTo("GET", QStringLiteral("/api/v1/media/801")).size(), 8);
        QVERIFY(tray->busy());
        QTRY_VERIFY(composer_->canPost());

        // Cancelled, nobody asks any more; refused, it is said.
        server_->answerNext("POST", QStringLiteral("/api/v2/media"), 202, R"({"id":"802","url":null})");
        server_->answerNext("GET", QStringLiteral("/api/v1/media/802"), 422, R"({"error":"Not a video"})");
        tray->attach(picture());
        QTRY_VERIFY(!tray->busy());
        QCOMPARE(tray->data(tray->index(1), AttachmentModel::ErrorRole).toString(),
                 QStringLiteral("Not a video"));
        QVERIFY(!composer_->canPost());
        tray->remove(1);
        QVERIFY(composer_->canPost());
    }

    void aDraftKeepsWhatWasNotUploadedYet()
    {
        startSignedIn();
        composer_->setBody(QStringLiteral("With a picture"));
        composer_->attachments()->attach(picture(), QStringLiteral("A beach"));
        composer_->saveDraft();
        const QString id = composer_->draftId();
        composer_->reset();
        QCOMPARE(composer_->attachments()->rowCount(), 0);
        composer_->openDraft(id);
        QCOMPARE(composer_->attachments()->rowCount(), 1);
        QTRY_VERIFY(composer_->canPost());
        // One the server has cleared away meanwhile is sent again.
        composer_->saveDraft();
        composer_->reset();
        server_->answerNext("GET", QStringLiteral("/api/v1/media/802"), 404);
        server_->clearLog();
        composer_->openDraft(id);
        QTRY_COMPARE(server_->requestsTo("POST", QStringLiteral("/api/v2/media")).size(), 1);
        QTRY_VERIFY(composer_->canPost());
    }

    void picturesMadeHereArePrivateAndGoWithThePost()
    {
        startSignedIn();
        const QString file = composer_->temporaryImageUrl().toLocalFile();
        QImage image(4, 4, QImage::Format_RGB32);
        image.fill(Qt::red);
        QVERIFY(image.save(file));
#ifndef Q_OS_WIN
        const auto others = QFileDevice::ReadGroup | QFileDevice::ReadOther;
        QVERIFY(!(QFile::permissions(file) & others));
        QVERIFY(!(QFile::permissions(QFileInfo(file).absolutePath()) & others));
#endif
        composer_->attachments()->attach(QUrl::fromLocalFile(file));
        QTRY_VERIFY(composer_->canPost());
        // Kept while a draft has it.
        composer_->saveDraft();
        const QString id = composer_->draftId();
        composer_->reset();
        QVERIFY(QFile::exists(file));
        composer_->openDraft(id);
        QTRY_VERIFY(composer_->canPost());
        QSignalSpy posted(composer_.get(), &ComposerController::posted);
        composer_->post();
        QTRY_COMPARE(posted.count(), 1);
        QVERIFY(!QFile::exists(file));
    }

    void aFileNameCannotBreakTheUpload()
    {
#ifdef Q_OS_WIN
        QSKIP("Such a name cannot exist there");
#endif
        startSignedIn();
        composer_->attachments()->attach(picture(QStringLiteral("a \"b\"; ü #1.png")));
        QTRY_VERIFY(composer_->canPost());
        const auto uploads = server_->requestsTo("POST", QStringLiteral("/api/v2/media"));
        QCOMPARE(uploads.size(), 1);
        QVERIFY2(uploads.first().body.contains("filename=\"a %22b%22; ü #1.png\""),
                 uploads.first().body.left(200).constData());
    }

    void aFileFromTheNextcloudUsesItsLogin()
    {
        startSignedIn();
        AttachmentModel* tray = composer_->attachments();
        tray->attachNextcloudFile(QStringLiteral("/Photos/beach.jpg"));
        // Without the login nothing is asked, and it is said.
        QTRY_VERIFY(!tray->busy());
        QVERIFY(!composer_->canPost());
        QCOMPARE(server_->requestsTo("POST", QStringLiteral("/media/from-file")).size(), 0);
        session_->postingClient()->setNextcloudLogin(QStringLiteral("alice"), QStringLiteral("app-password"));
        tray->retry(0);
        QTRY_VERIFY(composer_->canPost());
        QVERIFY(server_->requestsTo("POST", QStringLiteral("/media/from-file")).first()
                    .authorization.startsWith("Basic "));
    }

    // ---- Editing, deleting to write again, scheduled posts ---------------------

    /// A post as a server answers it, with what `fields` say.
    static QByteArray postJson(const QJsonObject& fields)
    {
        QJsonObject s{{QStringLiteral("id"), QStringLiteral("9")},
                      {QStringLiteral("content"), QStringLiteral("<p>Which?</p>")},
                      {QStringLiteral("visibility"), QStringLiteral("unlisted")},
                      {QStringLiteral("created_at"), QStringLiteral("2026-12-20T10:00:00.000Z")},
                      {QStringLiteral("language"), QStringLiteral("de")},
                      {QStringLiteral("uri"), QStringLiteral("https://cloud.example/9")},
                      {QStringLiteral("account"),
                       QJsonObject{{QStringLiteral("id"), QStringLiteral("1")},
                                   {QStringLiteral("username"), QStringLiteral("alice")},
                                   {QStringLiteral("acct"), QStringLiteral("alice")}}}};
        for (auto it = fields.begin(); it != fields.end(); ++it) {
            s[it.key()] = it.value();
        }
        return QJsonDocument(s).toJson(QJsonDocument::Compact);
    }

    static QJsonObject pollJson(const QDateTime& ends, bool hidden)
    {
        const auto option = [hidden](const char* title) {
            return QJsonObject{{QStringLiteral("title"), QString::fromLatin1(title)},
                               {QStringLiteral("votes_count"), hidden ? QJsonValue() : QJsonValue(3)}};
        };
        return {{QStringLiteral("poll"),
                 QJsonObject{{QStringLiteral("id"), QStringLiteral("4")},
                             {QStringLiteral("expires_at"), ends.toUTC().toString(Qt::ISODateWithMs)},
                             {QStringLiteral("expired"), ends < QDateTime::currentDateTime()},
                             {QStringLiteral("multiple"), true},
                             {QStringLiteral("options"), QJsonArray{option("Tea"), option("Coffee")}}}}};
    }

    void openEdit(const QJsonObject& fields)
    {
        QSignalSpy opened(composer_.get(), &ComposerController::openRequested);
        server_->answerNext("GET", QStringLiteral("/api/v1/statuses/9"), 200, postJson(fields));
        composer_->beginEdit(QStringLiteral("9"));
        QTRY_COMPARE(opened.count(), 1);
    }

    [[nodiscard]] QJsonObject savedEdit()
    {
        composer_->setBody(QStringLiteral("Which one?"));
        composer_->post();
        const auto puts = [this] {
            return server_->requestsTo("PUT", QStringLiteral("/api/v1/statuses/9"));
        };
        [&] { QTRY_VERIFY(!puts().isEmpty()); }();
        return QJsonDocument::fromJson(puts().last().body).object();
    }

    void anEditedPollKeepsItsEnd()
    {
        mastodon_ = true;
        startSignedIn();
        const QDateTime ends = QDateTime::currentDateTimeUtc().addSecs(7200);
        openEdit(pollJson(ends, true));
        QVERIFY(!composer_->pollLocked());
        QVERIFY(composer_->pollMultiple());
        const QJsonObject poll = savedEdit().value(u"poll").toObject();
        QVERIFY(std::abs(poll.value(u"expires_in").toInt() - 7200) < 60);
        QVERIFY(poll.value(u"hide_totals").toBool());
        QVERIFY(poll.value(u"multiple").toBool());
        QCOMPARE(poll.value(u"options").toArray().size(), 2);
    }

    void anotherEndCanBeChosen()
    {
        mastodon_ = true;
        startSignedIn();
        openEdit(pollJson(QDateTime::currentDateTimeUtc().addSecs(7200), false));
        composer_->choosePollDuration(86400);
        const QJsonObject poll = savedEdit().value(u"poll").toObject();
        QCOMPARE(poll.value(u"expires_in").toInt(), 86400);
        QVERIFY(!poll.contains(u"hide_totals"));
    }

    void onNextcloudAnEditLeavesThePollAlone()
    {
        startSignedIn();
        openEdit(pollJson(QDateTime::currentDateTimeUtc().addSecs(-7200), false));
        QVERIFY(composer_->pollEnabled());
        QVERIFY(composer_->pollLocked());
        QVERIFY(!savedEdit().contains(u"poll"));
    }

    void writingAgainReadsThePostBeforeDeletingIt()
    {
        startSignedIn();
        const QJsonObject bob{{QStringLiteral("id"), 2}, {QStringLiteral("username"), QStringLiteral("bob")},
                              {QStringLiteral("acct"), QStringLiteral("bob@other.example")}};
        QJsonObject quoted = QJsonDocument::fromJson(postJson({})).object();
        quoted[u"id"] = QStringLiteral("77");
        quoted[u"account"] = bob;
        QJsonObject fields = pollJson(QDateTime::fromString(QStringLiteral("2026-12-23T10:00:00Z"), Qt::ISODate), false);
        fields[u"in_reply_to_id"] = 55;   // some servers' ids are numbers
        fields[u"in_reply_to_account_id"] = 2;
        fields[u"mentions"] = QJsonArray{bob};
        fields[u"quote"] = QJsonObject{{QStringLiteral("state"), QStringLiteral("accepted")},
                                       {QStringLiteral("quoted_status"), quoted}};
        // The source cannot be read: nothing is deleted.
        server_->answerNext("GET", QStringLiteral("/api/v1/statuses/9"), 200, postJson(fields), 2);
        server_->answerNext("GET", QStringLiteral("/api/v1/statuses/9/source"), 500);
        QSignalSpy said(composer_.get(), &ComposerController::notice);
        composer_->redraft(QStringLiteral("9"));
        QTRY_COMPARE(said.count(), 1);
        QCOMPARE(server_->requestsTo("DELETE", QStringLiteral("/statuses/9")).size(), 0);

        QSignalSpy opened(composer_.get(), &ComposerController::openRequested);
        composer_->redraft(QStringLiteral("9"));
        QTRY_COMPARE(opened.count(), 1);
        QCOMPARE(server_->requestsTo("DELETE", QStringLiteral("/statuses/9")).size(), 1);
        QCOMPARE(composer_->drafts().size(), 1);
        const QJsonObject p = composer_->buildPayload();
        QCOMPARE(p.value(u"status").toString(), QStringLiteral("Source of 9"));
        QCOMPARE(p.value(u"visibility").toString(), QStringLiteral("unlisted"));
        QCOMPARE(p.value(u"language").toString(), QStringLiteral("de"));
        QCOMPARE(p.value(u"in_reply_to_id").toString(), QStringLiteral("55"));
        QCOMPARE(p.value(u"quoted_status_id").toString(), QStringLiteral("77"));
        QCOMPARE(p.value(u"poll").toObject().value(u"expires_in").toInt(), 3 * 86400);
        QCOMPARE(composer_->replyToHandle(), QStringLiteral("@bob@other.example"));
    }

    void aScheduledPostSentNowIsNeverLost()
    {
        startSignedIn();
        const QByteArray list = R"([{"id":3,"scheduled_at":"2027-01-01T10:00:00.000Z","params":{
            "text":"New year","visibility":"unlisted","quoted_status_id":"77","reply_policy":"followers",
            "poll":{"options":["A","B"],"expires_in":3600,"multiple":false}},"media_attachments":[]}])";
        server_->answerNext("GET", QStringLiteral("/api/v1/scheduled_statuses"), 200, list, 9);
        composer_->refreshScheduled();
        QTRY_COMPARE(composer_->scheduledPosts().size(), 1);
        server_->answerNext("POST", kStatuses, 422, R"({"error":"No."})");
        QSignalSpy said(composer_.get(), &ComposerController::notice);
        composer_->postScheduledNow(QStringLiteral("3"));
        QTRY_COMPARE(said.count(), 1);
        QCOMPARE(server_->requestsTo("DELETE", QStringLiteral("/scheduled_statuses/3")).size(), 1);
        const QJsonObject sent = server_->sentPosts().first();
        QCOMPARE(sent.value(u"quoted_status_id").toString(), QStringLiteral("77"));
        QCOMPARE(sent.value(u"reply_policy").toString(), QStringLiteral("followers"));
        QCOMPARE(sent.value(u"poll").toObject().value(u"options").toArray().size(), 2);
        QCOMPARE(composer_->drafts().size(), 1);
        QCOMPARE(composer_->outboxCount(), 0);
    }

    // ---- Conversations and stories ---------------------------------------------

    void openingAnEmptyConversationInvalidatesPreviousLoad()
    {
        startSignedIn();
        ChatController* chat = session_->chat();
        const QByteArray old = R"({"id":"91","content":"<p>Old message</p>","visibility":"direct","account":{"id":"2","username":"bob"}})";
        server_->answerNext("GET", QStringLiteral("/api/v1/statuses/91"), 200, old);
        server_->answerNext("GET", QStringLiteral("/api/v1/statuses/91/context"), 200,
                            R"({"ancestors":[],"descendants":[]})");
        chat->openConversation(QStringLiteral("Bob"), QStringLiteral("@bob"), QStringLiteral("91"));
        QVERIFY(chat->loading());
        // MockReply finishes on the next event-loop turn, after the switch.
        chat->openConversation(QStringLiteral("Carol"), QStringLiteral("@carol"), {});
        QVERIFY(!chat->loading());
        QTest::qWait(100);
        QVERIFY(chat->messages().isEmpty());
        QCOMPARE(chat->title(), QStringLiteral("Carol"));
        chat->setDraft(QStringLiteral("Only for Carol"));
        chat->sendDraft();
        QTRY_COMPARE(creates().size(), 1);
        QVERIFY(!server_->sentPosts().first().contains(u"in_reply_to_id"));
    }

    void openingLongConversationPublishesMessagesOnce()
    {
        startSignedIn();
        ChatController* chat = session_->chat();
        const QJsonObject account{{QStringLiteral("id"), QStringLiteral("2")},
                                  {QStringLiteral("username"), QStringLiteral("bob")}};
        const auto status = [&account](int i, const QString& visibility) {
            return QJsonObject{{QStringLiteral("id"), QString::number(i)},
                               {QStringLiteral("visibility"), visibility},
                               {QStringLiteral("account"), account},
                               {QStringLiteral("content"), QStringLiteral("<p>Message %1</p>").arg(i)},
                               {QStringLiteral("created_at"), QDateTime::fromSecsSinceEpoch(i, QTimeZone::UTC).toString(Qt::ISODate)}};
        };
        QJsonArray history;
        for (int i = 1000; i >= 1; --i) {
            history.append(status(i, QStringLiteral("direct")));
        }
        history.append(status(1002, QStringLiteral("public")));
        server_->answerNext("GET", QStringLiteral("/api/v1/statuses/1001"), 200,
                            QJsonDocument(status(1001, QStringLiteral("direct"))).toJson());
        const QJsonObject context{{QStringLiteral("ancestors"), history},
                                  {QStringLiteral("descendants"), QJsonArray()}};
        server_->answerNext("GET", QStringLiteral("/api/v1/statuses/1001/context"), 200,
                            QJsonDocument(context).toJson());
        QSignalSpy changes(chat, &ChatController::messagesChanged);
        chat->openConversation(QStringLiteral("Bob"), QStringLiteral("@bob"), QStringLiteral("1001"));
        QTRY_VERIFY(!chat->loading());
        QCOMPARE(chat->messages().size(), 1001);
        QCOMPARE(chat->messages().first().toMap().value(QStringLiteral("id")).toString(), QStringLiteral("1"));
        QCOMPARE(chat->messages().last().toMap().value(QStringLiteral("id")).toString(), QStringLiteral("1001"));
        QCOMPARE(changes.count(), 1);
        chat->setDraft(QStringLiteral("Reply"));
        QCOMPARE(changes.count(), 1);
    }

    void aMessageStaysUntilItIsSent()
    {
        startSignedIn();
        ChatController* chat = session_->chat();
        chat->startNew(QStringLiteral("@bob @carol@other.example"), QStringLiteral("Bob, Carol"));
        chat->setDraft(QStringLiteral("Hi @bobby"));
        server_->answerNext("POST", kStatuses, 500, R"({"error":"Broken"})");
        chat->sendDraft();
        QVERIFY(chat->sending());
        chat->sendDraft();   // a second press sends nothing
        QTRY_VERIFY(!chat->sending());
        QCOMPARE(creates().size(), 1);
        QCOMPARE(chat->draft(), QStringLiteral("Hi @bobby"));
        QVERIFY(chat->error().contains(QLatin1String("Broken")));
        // "@bobby" is not Bob.
        QCOMPARE(server_->sentPosts().first().value(u"status").toString(),
                 QStringLiteral("@bob @carol@other.example Hi @bobby"));
        chat->sendDraft();
        QTRY_VERIFY(chat->draft().isEmpty());
        QCOMPARE(creates().size(), 2);
        QCOMPARE(creates().at(0).idempotencyKey, creates().at(1).idempotencyKey);
        QCOMPARE(server_->sentPosts().last().value(u"visibility").toString(), QStringLiteral("direct"));
    }

    void everyConversationHasItsOwnText()
    {
        startWithTwoAccounts();
        ChatController* chat = session_->chat();
        chat->startNew(QStringLiteral("@bob"), QStringLiteral("Bob"));
        chat->setDraft(QStringLiteral("Only for Bob"));
        const int withBob = chat->conversation();
        chat->startNew(QStringLiteral("@carol"), QStringLiteral("Carol"));
        QVERIFY(chat->draft().isEmpty());
        QVERIFY(chat->conversation() != withBob);
        chat->startNew(QStringLiteral("@bob"), QStringLiteral("Bob"));
        QCOMPARE(chat->draft(), QStringLiteral("Only for Bob"));
        // Sent as Alice even when Bea is shown before it is out, and never
        // in Bea's conversation with him.
        chat->sendDraft();
        session_->switchAccount(bea_);
        chat->startNew(QStringLiteral("@bob"), QStringLiteral("Bob"));
        QVERIFY(chat->draft().isEmpty());
        QTRY_COMPARE(creates().size(), 1);
        QCOMPARE(creates().first().authorization, QByteArray("Bearer ") + kAlice.toUtf8());
        QTest::qWait(50);
        QVERIFY(chat->messages().isEmpty());
    }

    void aStoryStaysWithItsAccount()
    {
        stories_ = true;
        startWithTwoAccounts();
        StoriesController* stories = session_->stories();
        QVERIFY(stories->available());
        QSignalSpy posted(stories, &StoriesController::posted);
        stories->post(picture(), QStringLiteral("Sunset"), 10, QStringLiteral("The sun over the sea"));
        session_->switchAccount(bea_);
        QTRY_COMPARE(posted.count(), 1);
        QVERIFY(posted.first().first().toBool());
        QVERIFY(!stories->posting());
        for (const QString& path : {QStringLiteral("/api/v2/media"), QStringLiteral("/api/v1/stories")}) {
            const auto sent = server_->requestsTo("POST", path);
            QCOMPARE(sent.size(), 1);
            QCOMPARE(sent.first().authorization, QByteArray("Bearer ") + kAlice.toUtf8());
        }
        QVERIFY(server_->requestsTo("POST", QStringLiteral("/api/v2/media")).first().body
                    .contains("The sun over the sea"));
    }

    // ---- Posting from another account, and as a team ---------------------------

    void aPostCanMoveToAnotherAccount()
    {
        startWithTwoAccounts();
        QCOMPARE(composer_->accounts().size(), 2);
        const QString id = timeline_->statusIdAt(0);
        const QString address = QStringLiteral("https://cloud.example/@alice/7");
        timeline_->modifyStatus(id, [&address](models::Status& s) { s.url = QUrl(address); });
        session_->reply(id);
        composer_->setBody(composer_->body() + QStringLiteral("From my other account"));
        composer_->attachments()->attach(picture(), QStringLiteral("A beach"));
        QTRY_VERIFY(!composer_->attachments()->busy());
        composer_->saveDraft();
        server_->clearLog();
        composer_->postFrom(bea_);
        QVERIFY(composer_->switchingAccount());
        QVERIFY(!composer_->canPost());
        QTRY_COMPARE(composer_->author().value(QStringLiteral("id")).toString(), bea_);
        const auto lookups = server_->requestsTo("GET", QStringLiteral("/api/v2/search"));
        QCOMPARE(lookups.size(), 1);
        QCOMPARE(lookups.first().authorization, QByteArray("Bearer ") + kBea.toUtf8());
        QCOMPARE(QUrlQuery(lookups.first().url).queryItemValue(QStringLiteral("resolve")), QStringLiteral("true"));
        QTRY_VERIFY(composer_->canPost());
        composer_->post();
        QTRY_COMPARE(creates().size(), 1);
        QCOMPARE(creates().first().authorization, QByteArray("Bearer ") + kBea.toUtf8());
        // The mock's own id for that address, not the one Alice's server has.
        QCOMPARE(server_->sentPosts().first().value(u"in_reply_to_id").toString(), QStringLiteral("907"));
        const auto uploads = server_->requestsTo("POST", QStringLiteral("/api/v2/media"));
        QCOMPARE(uploads.size(), 1);
        QCOMPARE(uploads.first().authorization, QByteArray("Bearer ") + kBea.toUtf8());
        QVERIFY(uploads.first().body.contains("A beach"));
        // Alice's draft moved along; the next post is hers again.
        QTRY_VERIFY(composer_->authorIsShown());
        QCOMPARE(composer_->drafts().size(), 0);
    }

    void aPostStaysWhenTheOtherServerCannotFindWhatItAnswers()
    {
        startWithTwoAccounts();
        ReplyTarget target;
        target.statusId = QStringLiteral("7");
        target.url = QStringLiteral("https://elsewhere.example/private/7");
        target.handle = QStringLiteral("@bob");
        QVERIFY(composer_->reply(target));
        QSignalSpy said(composer_.get(), &ComposerController::accountError);
        composer_->postFrom(bea_);
        QTRY_COMPARE(said.count(), 1);
        QVERIFY(said.first().first().toString().contains(QLatin1String("bea@cloud.example")));
        QVERIFY(composer_->authorIsShown());
        QVERIFY(composer_->replying());
        QVERIFY(!composer_->switchingAccount());
    }

    void whatBelongsToAnAccountCannotMove()
    {
        startWithTwoAccounts();
        QVERIFY(composer_->accountProblem().isEmpty());
        composer_->attachments()->addExisting(QStringLiteral("5"), {}, {}, false, false);
        QVERIFY(!composer_->accountProblem().isEmpty());
        composer_->attachments()->remove(0);
        QVERIFY(composer_->accountProblem().isEmpty());
        openEdit({});
        QVERIFY(!composer_->accountProblem().isEmpty());
    }

    void aTeamCanBeChosen()
    {
        startSignedIn();
        server_->answerNext("GET", QStringLiteral("/api/v1.1/teams"), 200,
                            R"({"teams":[{"id":"70","username":"garden","acct":"garden","display_name":"The Garden"}]})");
        composer_->loadTeams();
        QTRY_COMPARE(composer_->teams().size(), 1);
        QCOMPARE(composer_->teams().first().toMap().value(QStringLiteral("name")).toString(),
                 QStringLiteral("The Garden"));
        composer_->setPostAs(QStringLiteral("garden"));
        composer_->setBody(QStringLiteral("Tomatoes!"));
        composer_->post();
        QTRY_COMPARE(server_->sentPosts().size(), 1);
        QCOMPARE(server_->sentPosts().first().value(u"post_as").toString(), QStringLiteral("garden"));
        QTRY_VERIFY(composer_->postAs().isEmpty());
    }

    // ---- Pictures in a conversation ----------------------------------------------

    void aMessageCanBeJustAPicture()
    {
        startSignedIn();
        ChatController* chat = session_->chat();
        chat->startNew(QStringLiteral("@bob"), QStringLiteral("Bob"));
        QVERIFY(!chat->canSend());
        AttachmentModel* tray = chat->attachments();
        QCOMPARE(chat->attachments(), tray);
        tray->attach(picture());
        QVERIFY(!chat->canSend());   // still uploading
        QTRY_VERIFY(chat->canSend());
        tray->setDescription(0, QStringLiteral("A beach"));
        server_->answerNext("POST", kStatuses, 500, R"({"error":"Broken"})");
        chat->sendDraft();
        QTRY_VERIFY(!chat->error().isEmpty());
        QCOMPARE(tray->rowCount(), 1);
        chat->sendDraft();
        QTRY_COMPARE(tray->rowCount(), 0);
        QCOMPARE(creates().size(), 2);
        QCOMPARE(creates().at(0).idempotencyKey, creates().at(1).idempotencyKey);
        const QJsonObject sent = server_->sentPosts().last();
        QCOMPARE(sent.value(u"status").toString(), QStringLiteral("@bob"));
        QCOMPARE(sent.value(u"media_ids").toArray().size(), 1);
        QCOMPARE(sent.value(u"visibility").toString(), QStringLiteral("direct"));
        // The description was on the server before the message went out.
        const auto log = server_->requests();
        qsizetype described = -1;
        qsizetype posted = -1;
        for (qsizetype i = 0; i < log.size(); ++i) {
            if (log.at(i).method == "PUT" && log.at(i).body.contains("beach")) {
                described = i;
            } else if (log.at(i).method == "POST" && log.at(i).url.path() == kStatuses && posted < 0) {
                posted = i;
            }
        }
        QVERIFY(described >= 0 && described < posted);
    }

    void aPictureStaysInItsConversation()
    {
        startWithTwoAccounts();
        ChatController* chat = session_->chat();
        chat->startNew(QStringLiteral("@bob"), QStringLiteral("Bob"));
        chat->attachments()->attach(picture());
        chat->startNew(QStringLiteral("@carol"), QStringLiteral("Carol"));
        QCOMPARE(chat->attachments()->rowCount(), 0);
        session_->switchAccount(bea_);
        chat->startNew(QStringLiteral("@bob"), QStringLiteral("Bob"));
        QCOMPARE(chat->attachments()->rowCount(), 0);
        session_->switchAccount(alice_);
        chat->startNew(QStringLiteral("@bob"), QStringLiteral("Bob"));
        QCOMPARE(chat->attachments()->rowCount(), 1);
        QTRY_VERIFY(chat->canSend());
        const auto uploads = server_->requestsTo("POST", QStringLiteral("/api/v2/media"));
        QCOMPARE(uploads.size(), 1);
        QCOMPARE(uploads.first().authorization, QByteArray("Bearer ") + kAlice.toUtf8());
    }

    void aCallLinkLeavesThePictureBehind()
    {
        startSignedIn();
        ChatController* chat = session_->chat();
        chat->startNew(QStringLiteral("@bob"), QStringLiteral("Bob"));
        chat->attachments()->attach(picture());
        QTRY_VERIFY(chat->canSend());
        chat->send(QStringLiteral("Join me in a call: https://cloud.example/call/abc"));
        QTRY_VERIFY(!chat->sending());
        QCOMPARE(server_->sentPosts().size(), 1);
        QVERIFY(!server_->sentPosts().first().contains(u"media_ids"));
        QCOMPARE(chat->attachments()->rowCount(), 1);
    }

    void aDrawnStoryIsUploadedWithItsWords()
    {
        stories_ = true;
        startSignedIn();
        StoriesController* stories = session_->stories();
        QSignalSpy posted(stories, &StoriesController::posted);
        QImage drawn(1080, 1920, QImage::Format_ARGB32_Premultiplied);
        drawn.fill(Qt::darkGreen);
        stories->postPicture(drawn, {}, 5, QStringLiteral("Happy solstice"));
        QVERIFY(stories->posting());
        // Tidying up after another post leaves it alone.
        composer_->setBody(QStringLiteral("Something else"));
        composer_->post();
        QTRY_COMPARE(posted.count(), 1);
        QVERIFY(posted.first().first().toBool());
        const auto upload = server_->requestsTo("POST", QStringLiteral("/api/v2/media"));
        QCOMPARE(upload.size(), 1);
        QVERIFY(upload.first().body.contains("Happy solstice"));
        QVERIFY(upload.first().body.contains("image/jpeg"));
        QVERIFY(upload.first().body.contains(QByteArray::fromHex("ffd8ff")));
        // Nothing stays behind.
        QTRY_VERIFY(QDir(privatemedia::folder()).isEmpty());
        stories->postPicture(QVariant(), {}, 5, {});
        QCOMPARE(posted.count(), 2);
        QVERIFY(!posted.last().first().toBool());
        QVERIFY(!stories->posting());
    }
};

QTEST_MAIN(TestPosting)
#include "tst_Posting.moc"

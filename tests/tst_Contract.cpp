// SPDX-License-Identifier: GPL-3.0-or-later
// 12 §2 — the shared contract corpus, replayed through this client's
// decoders. See tests/contract/README.md for why it exists: two hand-written
// clients against one prose specification agree with their own mock servers
// by construction and with each other by luck.
//
// This test deliberately reads files rather than embedding the payloads. The
// corpus is meant to be shared with the Apple app, and a corpus compiled into
// one client's test binary cannot be.

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTest>

#include "aloha/models/Account.h"
#include "aloha/models/Instance.h"
#include "aloha/models/Json.h"
#include "aloha/models/ServerCapabilities.h"
#include "aloha/models/Status.h"

using namespace aloha::models;

namespace {

QDir corpusDir()
{
    return QDir(QStringLiteral(ALOHA_CONTRACT_DIR));
}

QJsonDocument readJson(const QString& name)
{
    QFile file(corpusDir().filePath(name));
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    QJsonParseError error{};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &error);
    if (error.error != QJsonParseError::NoError) {
        qWarning() << name << "is not valid JSON:" << error.errorString();
        return {};
    }
    return doc;
}

}  // namespace

class TestContract : public QObject {
    Q_OBJECT

private Q_SLOTS:
    void everyFixtureIsListedAndEveryListingHasAFixture();
    void statusFixtures_data();
    void statusFixtures();
    void accountFixture();
    void aBadEntityDoesNotFailItsPage();
    void instanceFixture();
    void conversationFixture();
};

void TestContract::everyFixtureIsListedAndEveryListingHasAFixture()
{
    // A fixture nobody asserts against is dead weight, and an expectation
    // whose payload has been deleted is a test that silently stopped running.
    const QJsonObject expectations = readJson(QStringLiteral("expectations.json")).object();
    QVERIFY2(!expectations.isEmpty(), "expectations.json did not load");

    QStringList listed;
    for (const QString& key : expectations.keys()) {
        if (!key.startsWith(u'_')) {
            listed.append(key);
        }
    }
    QStringList present = corpusDir().entryList({QStringLiteral("*.json")}, QDir::Files);
    present.removeAll(QStringLiteral("expectations.json"));

    listed.sort();
    present.sort();
    QCOMPARE(listed, present);

    // Every entry has to say where its payload came from, or a disagreement
    // with the server cannot be settled.
    for (const QString& key : listed) {
        QVERIFY2(!expectations.value(key).toObject().value(u"source").toString().isEmpty(),
                 qPrintable(key + QStringLiteral(" has no source")));
    }
}

void TestContract::statusFixtures_data()
{
    QTest::addColumn<QString>("fixture");
    const QJsonObject expectations = readJson(QStringLiteral("expectations.json")).object();
    for (const QString& key : expectations.keys()) {
        if (expectations.value(key).toObject().value(u"kind").toString()
            == QLatin1String("status")) {
            QTest::newRow(qPrintable(key)) << key;
        }
    }
}

void TestContract::statusFixtures()
{
    QFETCH(QString, fixture);

    const QJsonObject expect = readJson(QStringLiteral("expectations.json"))
                                   .object()
                                   .value(fixture)
                                   .toObject()
                                   .value(u"expect")
                                   .toObject();
    const auto decoded = Status::fromJson(readJson(fixture).object());
    QVERIFY2(decoded.has_value(),
             qPrintable(fixture + QStringLiteral(" did not decode")));
    const Status& status = *decoded;

    auto check = [&expect](const QString& key, auto&& assertion) {
        if (expect.contains(key)) {
            assertion(expect.value(key));
        }
    };

    check(QStringLiteral("id"), [&](const QJsonValue& v) {
        QCOMPARE(status.id, v.toString());
    });
    check(QStringLiteral("accountId"), [&](const QJsonValue& v) {
        QCOMPARE(status.account.id, v.toString());
    });
    check(QStringLiteral("language"), [&](const QJsonValue& v) {
        QCOMPARE(status.language, v.toString());
    });
    check(QStringLiteral("visibility"), [&](const QJsonValue& v) {
        QCOMPARE(status.visibilityRaw, v.toString());
    });
    check(QStringLiteral("favouritesCount"), [&](const QJsonValue& v) {
        QCOMPARE(status.favouritesCount, v.toInt());
    });
    check(QStringLiteral("attachmentCount"), [&](const QJsonValue& v) {
        QCOMPARE(static_cast<int>(status.attachments.size()), v.toInt());
    });
    check(QStringLiteral("isBoost"), [&](const QJsonValue& v) {
        QCOMPARE(status.isBoost(), v.toBool());
    });
    check(QStringLiteral("hasContentWarning"), [&](const QJsonValue& v) {
        QCOMPARE(status.hasContentWarning(), v.toBool());
    });
    check(QStringLiteral("accountHandle"), [&](const QJsonValue& v) {
        QCOMPARE(status.account.acct, v.toString());
    });
    check(QStringLiteral("accountIsRemote"), [&](const QJsonValue& v) {
        QCOMPARE(status.account.isRemote(), v.toBool());
    });
    check(QStringLiteral("tagNames"), [&](const QJsonValue& v) {
        QStringList names;
        for (const Tag& tag : status.tags) {
            names.append(tag.name);
        }
        QStringList wanted;
        for (const QJsonValue& entry : v.toArray()) {
            wanted.append(entry.toString());
        }
        QCOMPARE(names, wanted);
    });

    // -- Polls --------------------------------------------------------------
    check(QStringLiteral("hasPoll"), [&](const QJsonValue& v) {
        QCOMPARE(status.poll.has_value(), v.toBool());
    });
    if (status.poll) {
        const Poll& poll = *status.poll;
        check(QStringLiteral("pollId"), [&](const QJsonValue& v) {
            QCOMPARE(poll.id, v.toString());
        });
        check(QStringLiteral("pollVoted"), [&](const QJsonValue& v) {
            QCOMPARE(poll.voted, v.toBool());
        });
        check(QStringLiteral("pollExpired"), [&](const QJsonValue& v) {
            QCOMPARE(poll.expired, v.toBool());
        });
        check(QStringLiteral("pollMultiple"), [&](const QJsonValue& v) {
            QCOMPARE(poll.multiple, v.toBool());
        });
        check(QStringLiteral("pollOptionCount"), [&](const QJsonValue& v) {
            QCOMPARE(static_cast<int>(poll.options.size()), v.toInt());
        });
        check(QStringLiteral("pollOptionsWithCounts"), [&](const QJsonValue& v) {
            // The one that matters: null is absent, not zero.
            const auto withCounts = std::count_if(
                poll.options.cbegin(), poll.options.cend(),
                [](const PollOption& o) { return o.votesCount.has_value(); });
            QCOMPARE(static_cast<int>(withCounts), v.toInt());
        });
    }

    // -- Attachments --------------------------------------------------------
    if (!status.attachments.isEmpty()) {
        const MediaAttachment& media = status.attachments.front();
        check(QStringLiteral("attachmentKind"), [&](const QJsonValue& v) {
            QCOMPARE(media.kindRaw, v.toString());
        });
        check(QStringLiteral("hasHlsUrl"), [&](const QJsonValue& v) {
            QCOMPARE(media.hlsUrl.has_value(), v.toBool());
        });
        check(QStringLiteral("hasDescription"), [&](const QJsonValue& v) {
            QCOMPARE(media.hasDescription(), v.toBool());
        });
        check(QStringLiteral("hasBlurhash"), [&](const QJsonValue& v) {
            QCOMPARE(!media.blurhash.isEmpty(), v.toBool());
        });
        check(QStringLiteral("attachmentWidth"), [&](const QJsonValue& v) {
            QCOMPARE(media.original.width.value_or(-1), v.toInt());
        });
        check(QStringLiteral("attachmentHeight"), [&](const QJsonValue& v) {
            QCOMPARE(media.original.height.value_or(-1), v.toInt());
        });
        check(QStringLiteral("attachmentDuration"), [&](const QJsonValue& v) {
            QVERIFY(media.original.duration.has_value());
            QVERIFY(qAbs(*media.original.duration - v.toDouble()) < 0.001);
        });
    }
    check(QStringLiteral("hasDislikesCount"), [&](const QJsonValue& v) {
        QCOMPARE(status.dislikesCount.has_value(), v.toBool());
    });
}

void TestContract::accountFixture()
{
    const QString fixture = QStringLiteral("account-empty-avatar.json");
    const QJsonObject expect = readJson(QStringLiteral("expectations.json"))
                                   .object().value(fixture).toObject()
                                   .value(u"expect").toObject();

    const auto decoded = Account::fromJson(readJson(fixture).object());
    // 04 §2 rule 2 — an empty avatar is "no image", not a failed account.
    QVERIFY2(decoded.has_value(), "an empty avatar string must not fail the account");
    const Account& account = *decoded;

    QCOMPARE(account.id, expect.value(u"id").toString());
    QCOMPARE(account.avatar.has_value() && !account.avatar->isEmpty(),
             expect.value(u"hasAvatar").toBool());
    QCOMPARE(account.isRemote(), expect.value(u"isRemote").toBool());
    QCOMPARE(account.locked, expect.value(u"locked").toBool());
    // An empty display name falls back to the username rather than rendering
    // nothing, which is a bug people report.
    QCOMPARE(account.bestName(), expect.value(u"bestName").toString());
    QCOMPARE(static_cast<int>(account.fields.size()),
             expect.value(u"fieldCount").toInt());
    const auto verified = std::count_if(
        account.fields.cbegin(), account.fields.cend(),
        [](const AccountField& f) { return f.isVerified(); });
    QCOMPARE(static_cast<int>(verified), expect.value(u"verifiedFieldCount").toInt());
}

void TestContract::aBadEntityDoesNotFailItsPage()
{
    const QString fixture = QStringLiteral("timeline-with-one-bad-entity.json");
    const QJsonObject expect = readJson(QStringLiteral("expectations.json"))
                                   .object().value(fixture).toObject()
                                   .value(u"expect").toObject();

    int failures = 0;
    const QList<Status> page =
        lossyArray<Status>(readJson(fixture).array(), &failures);

    QCOMPARE(static_cast<int>(page.size()), expect.value(u"decodedCount").toInt());
    QCOMPARE(failures, expect.value(u"failureCount").toInt());
    QCOMPARE(page.front().id, expect.value(u"firstId").toString());
}

void TestContract::instanceFixture()
{
    const QString fixture = QStringLiteral("instance-v2-nextcloud.json");
    const QJsonObject expect = readJson(QStringLiteral("expectations.json"))
                                   .object().value(fixture).toObject()
                                   .value(u"expect").toObject();

    const auto decoded = Instance::fromJsonV2(readJson(fixture).object());
    QVERIFY(decoded.has_value());
    const Instance& instance = *decoded;

    QCOMPARE(instance.title, expect.value(u"title").toString());
    QCOMPARE(instance.limits.maxCharacters, expect.value(u"maxCharacters").toInt());
    QCOMPARE(instance.limits.maxMediaAttachments,
             expect.value(u"maxMediaAttachments").toInt());
    QCOMPARE(instance.limits.imageSizeLimit,
             static_cast<qint64>(expect.value(u"imageSizeLimit").toDouble()));
    QCOMPARE(instance.limits.videoSizeLimit,
             static_cast<qint64>(expect.value(u"videoSizeLimit").toDouble()));
    QCOMPARE(instance.limits.maxPollOptions, expect.value(u"maxPollOptions").toInt());
    QCOMPARE(static_cast<int>(instance.limits.supportedMimeTypes.size()),
             expect.value(u"supportedMimeTypeCount").toInt());

    // The one that decides whether this app spends its life trying to open a
    // WebSocket that will never open. `urls: {}` means no streaming.
    const ServerCapabilities capabilities = ServerCapabilities::fromInstance(
        instance, QUrl(QStringLiteral("https://cloud.example/")));
    const bool hasStreaming = capabilities.streamingUrl.has_value()
                              && !capabilities.streamingUrl->isEmpty();
    QCOMPARE(hasStreaming, expect.value(u"hasStreamingUrl").toBool());
    QCOMPARE(capabilities.translation, expect.value(u"translationEnabled").toBool());
}

void TestContract::conversationFixture()
{
    const QString fixture = QStringLiteral("conversation.json");
    const QJsonObject expect = readJson(QStringLiteral("expectations.json"))
                                   .object().value(fixture).toObject()
                                   .value(u"expect").toObject();
    const QJsonObject payload = readJson(fixture).object();

    // 05 §12 — the shape ConversationsModel reads. Asserted here against the
    // corpus rather than only against the model, so the corpus is the thing
    // both clients agree on.
    QCOMPARE(readId(payload.value(u"id")), expect.value(u"id").toString());
    QCOMPARE(readBool(payload.value(u"unread")), expect.value(u"unread").toBool());

    const QList<Account> participants =
        lossyArray<Account>(readArray(payload.value(u"accounts")));
    QCOMPARE(static_cast<int>(participants.size()),
             expect.value(u"participantCount").toInt());

    const auto last = Status::fromJson(readObject(payload.value(u"last_status")));
    QCOMPARE(last.has_value(), expect.value(u"hasLastStatus").toBool());
    if (last) {
        QCOMPARE(last->visibilityRaw, expect.value(u"lastStatusVisibility").toString());
    }
}

QTEST_MAIN(TestContract)
#include "tst_Contract.moc"

// SPDX-License-Identifier: GPL-3.0-or-later
// Answering a story, and reading the answers to one's own (06 §6), against
// the rules of the server's StoryInteractionService.

#include <QJsonArray>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTest>

#include "aloha/network/testing/MockServer.h"
#include "aloha/ui/StoryAnswers.h"

using namespace aloha;
using namespace aloha::ui;
using network::testing::MockServer;

class StoryAnswersTest : public QObject {
    Q_OBJECT

    std::unique_ptr<MockServer> server_;
    std::unique_ptr<network::ApiClient> client_;
    std::unique_ptr<StoryAnswers> answers_;
    const QString mine_ = MockServer::storyId(1, 1);
    const QString friends_ = MockServer::storyId(2, 1);

    QString noticeAfter(const std::function<void()>& what)
    {
        QSignalSpy notice(answers_.get(), &StoryAnswers::notice);
        what();
        return notice.count() > 0 || notice.wait(3000) ? notice.at(0).at(0).toString() : QString();
    }

private slots:
    void init()
    {
        server_ = std::make_unique<MockServer>(MockServer::Flavour::NextcloudRewritten);
        server_->setStoryPeople(2);
        client_ = std::make_unique<network::ApiClient>();
        client_->setNetworkAccessManager(server_.get());
        client_->setApiBase(QUrl(QStringLiteral("https://cloud.example/")));
        client_->setAccessToken(QStringLiteral("token"));
        answers_ = std::make_unique<StoryAnswers>();
        answers_->configure(client_.get());
    }
    void cleanup()
    {
        answers_.reset();
        client_.reset();
    }

    void anEmojiAndASentenceArrive()
    {
        QSignalSpy replied(answers_.get(), &StoryAnswers::replied);
        QCOMPARE(noticeAfter([&] { answers_->react(friends_, QStringLiteral("❤️")); }),
                 QStringLiteral("Reaction sent"));
        QCOMPARE(replied.count(), 0);
        // Signs a form gives a meaning to stay what they are.
        const QString words = QStringLiteral("Where is this? a&b=c + 100% ✨");
        QCOMPARE(noticeAfter([&] { answers_->reply(friends_, QStringLiteral("  ") + words); }),
                 QStringLiteral("Reply sent"));
        QCOMPARE(replied.count(), 1);
        QCOMPARE(replied.at(0).at(0).toString(), friends_);
        const QJsonArray said = server_->storyAnswers(friends_);
        QCOMPARE(said.size(), 2);
        QCOMPARE(said.at(0).toObject().value(u"type").toString(), QStringLiteral("reaction"));
        QCOMPARE(said.at(0).toObject().value(u"content").toString(), QStringLiteral("❤️"));
        QCOMPARE(said.at(1).toObject().value(u"type").toString(), QStringLiteral("reply"));
        QCOMPARE(said.at(1).toObject().value(u"content").toString(), words);
    }

    void aRefusalSaysWhyAndKeepsTheWords()
    {
        QSignalSpy replied(answers_.get(), &StoryAnswers::replied);
        for (int n = 0; n < 5; ++n) {
            QCOMPARE(noticeAfter([&] { answers_->react(friends_, QStringLiteral("🔥")); }),
                     QStringLiteral("Reaction sent"));
        }
        QCOMPARE(noticeAfter([&] { answers_->reply(friends_, QStringLiteral("One more")); }),
                 QStringLiteral("You have answered this story often enough."));
        QCOMPARE(noticeAfter([&] { answers_->reply(MockServer::storyId(9, 1), QStringLiteral("Hello")); }),
                 QStringLiteral("This story is no longer there."));
        QCOMPARE(replied.count(), 0);
        QVERIFY(!answers_->sending());
    }

    void onlyThePosterLearnsWhoWatchedAndWhatTheySaid()
    {
        QSignalSpy changed(answers_.get(), &StoryAnswers::listChanged);
        answers_->loadViewers(mine_);
        QVERIFY(answers_->loading());
        QTRY_VERIFY(!answers_->loading());
        QCOMPARE(answers_->people().size(), 3);
        QCOMPARE(answers_->people().at(0).toMap().value(QStringLiteral("name")).toString(),
                 QStringLiteral("friend2"));

        QCOMPARE(noticeAfter([&] { answers_->react(mine_, QStringLiteral("🎉")); }),
                 QStringLiteral("Reaction sent"));
        QCOMPARE(noticeAfter([&] { answers_->reply(mine_, QStringLiteral("<b>Nice</b>")); }),
                 QStringLiteral("Reply sent"));
        answers_->loadAnswers(mine_);
        QVERIFY(answers_->people().isEmpty());
        QTRY_VERIFY(!answers_->loading());
        QCOMPARE(answers_->people().size(), 2);
        const QVariantMap emoji = answers_->people().at(0).toMap();
        QCOMPARE(emoji.value(QStringLiteral("emoji")).toString(), QStringLiteral("🎉"));
        QVERIFY(emoji.value(QStringLiteral("text")).toString().isEmpty());
        QVERIFY(emoji.value(QStringLiteral("when")).toDateTime().isValid());
        QCOMPARE(answers_->people().at(1).toMap().value(QStringLiteral("text")).toString(),
                 QStringLiteral("<b>Nice</b>"));

        answers_->loadViewers(friends_);
        QTRY_VERIFY(!answers_->loading());
        QVERIFY(answers_->people().isEmpty());
        QVERIFY(!answers_->error().isEmpty());
    }

    void whatComesBackAfterASwitchIsDropped()
    {
        QSignalSpy notice(answers_.get(), &StoryAnswers::notice);
        answers_->react(friends_, QStringLiteral("🔥"));
        answers_->loadViewers(mine_);
        answers_->configure(client_.get());
        QVERIFY(!answers_->sending());
        QVERIFY(!answers_->loading());
        QTRY_COMPARE(server_->storyAnswers(friends_).size(), 1);
        QTest::qWait(100);
        QCOMPARE(notice.count(), 0);
        QVERIFY(answers_->people().isEmpty());
    }
};

QTEST_MAIN(StoryAnswersTest)
#include "tst_StoryAnswers.moc"

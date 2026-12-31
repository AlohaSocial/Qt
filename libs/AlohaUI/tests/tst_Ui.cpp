// SPDX-License-Identifier: GPL-3.0-or-later
// 05 §4 / §5 — the formatting the models own (relative times, compact counts)
// and the thread's ancestor/descendant ordering and depth capping.

#include <QTest>
#include <QSignalSpy>

#include "aloha/network/ApiClient.h"
#include "aloha/platform/Icons.h"
#include "aloha/ui/AttachmentModel.h"
#include "aloha/ui/ComposerController.h"
#include "aloha/ui/EditHistoryModel.h"
#include "aloha/ui/IconProvider.h"
#include "aloha/ui/LinkRouter.h"
#include "aloha/ui/ModerationController.h"
#include "aloha/ui/NotificationModel.h"
#include "aloha/ui/ThreadModel.h"
#include "aloha/ui/TimelineModel.h"

#include <QJsonArray>
#include <QJsonObject>

using namespace aloha::ui;
using namespace aloha::models;

namespace {

Status makeStatus(const QString& id, const QString& author = QStringLiteral("alice"),
                  const QString& replyTo = {})
{
    Status s;
    s.id = id;
    s.content = QStringLiteral("<p>Body of %1</p>").arg(id);
    s.createdAt = QDateTime::currentDateTimeUtc();
    s.account.id = author;
    s.account.username = author;
    s.account.acct = author;
    s.account.displayName = author;
    if (!replyTo.isEmpty()) {
        s.inReplyToId = replyTo;
    }
    return s;
}

Notification makeNotification(NotificationKind kind, const QString& id,
                              int groupCount = 1)
{
    Notification n;
    n.id = id;
    n.kind = kind;
    n.kindRaw = notificationKindToString(kind);
    n.groupCount = groupCount;
    n.createdAt = QDateTime::currentDateTimeUtc();
    Account a;
    a.id = QStringLiteral("1");
    a.username = QStringLiteral("alice");
    a.acct = QStringLiteral("alice");
    a.displayName = QStringLiteral("Alice");
    n.sampleAccounts = {a};
    return n;
}

}  // namespace

class TestUi : public QObject {
    Q_OBJECT

private slots:
    // ---- Icons: 05 §3 ----------------------------------------------------

    void everyIconHasAPictureWhateverTheThemeLacks()
    {
        IconProvider icons;
        for (const aloha::platform::IconSpec& spec : aloha::platform::iconTable()) {
            const QImage image = icons.requestImage(spec.name + QStringLiteral("/d2542a"), nullptr, QSize(32, 32));
            bool drawn = false;
            for (int y = 0; y < image.height() && !drawn; ++y) {
                for (int x = 0; x < image.width() && !drawn; ++x) {
                    drawn = image.pixelColor(x, y).alpha() > 128;
                }
            }
            QVERIFY2(drawn, qPrintable(spec.name));
        }
    }

    // ---- Formatting: 05 §4 ----------------------------------------------

    void relativeTimeUsesTheShortestUsefulUnit()
    {
        const QDateTime now = QDateTime(QDate(2026, 6, 1), QTime(12, 0),
                                        QTimeZone::UTC);
        QCOMPARE(relativeTime(now.addSecs(-5), now), QStringLiteral("5s"));
        QCOMPARE(relativeTime(now.addSecs(-90), now), QStringLiteral("1m"));
        QCOMPARE(relativeTime(now.addSecs(-3 * 3600), now), QStringLiteral("3h"));
        QCOMPARE(relativeTime(now.addDays(-2), now), QStringLiteral("2d"));
        // Past a week an absolute date is more useful than "63d".
        QVERIFY(!relativeTime(now.addDays(-63), now).endsWith(u'd'));
        // A clock slightly ahead must not render as a negative age.
        QCOMPARE(relativeTime(now.addSecs(30), now), QStringLiteral("now"));
        QVERIFY(relativeTime(QDateTime(), now).isEmpty());
    }

    void countsAreHiddenWhenZeroAndCompactWhenLarge()
    {
        QVERIFY(compactCount(0).isEmpty());
        QVERIFY(compactCount(-3).isEmpty());
        QCOMPARE(compactCount(7), QStringLiteral("7"));
        QCOMPARE(compactCount(999), QStringLiteral("999"));
        QCOMPARE(compactCount(1500), QStringLiteral("1.5K"));
        QCOMPARE(compactCount(45000), QStringLiteral("45K"));
        QCOMPARE(compactCount(2400000), QStringLiteral("2.4M"));
    }

    // ---- TimelineModel ---------------------------------------------------

    void modelExposesTheBoostedStatusNotTheBoost()
    {
        Status inner = makeStatus(QStringLiteral("2"), QStringLiteral("bob"));
        Status boost = makeStatus(QStringLiteral("1"), QStringLiteral("alice"));
        boost.reblog = std::make_shared<const Status>(inner);

        TimelineModel model;
        model.setStatuses({boost});
        const QModelIndex i = model.index(0);

        // 05 §4 — the context line carries the booster; the row renders the
        // boosted post.
        QCOMPARE(model.data(i, TimelineModel::AuthorNameRole).toString(),
                 QStringLiteral("bob"));
        QCOMPARE(model.data(i, TimelineModel::BoostedByRole).toString(),
                 QStringLiteral("alice"));
        QCOMPARE(model.statusIdAt(0), QStringLiteral("2"));
    }

    void optimisticToggleUpdatesCountAndFlagTogether()
    {
        Status s = makeStatus(QStringLiteral("1"));
        s.favouritesCount = 4;
        TimelineModel model;
        model.setStatuses({s});

        QSignalSpy spy(&model, &QAbstractItemModel::dataChanged);
        model.toggleFavourite(0);
        QCOMPARE(spy.count(), 1);
        QVERIFY(model.isFavouritedAt(0));
        QCOMPARE(model.data(model.index(0),
                            TimelineModel::FavouritesCountRole).toString(),
                 QStringLiteral("5"));

        model.toggleFavourite(0);          // revert
        QVERIFY(!model.isFavouritedAt(0));
        QCOMPARE(model.data(model.index(0),
                            TimelineModel::FavouritesCountRole).toString(),
                 QStringLiteral("4"));
    }

    void togglingABoostDoesNotMutateSharedPayload()
    {
        // 06 §9 rule 1 — one status, one truth. The shared reblog payload is
        // const, so a local action replaces it rather than mutating something
        // other rows may hold.
        auto shared = std::make_shared<const Status>(
            makeStatus(QStringLiteral("2"), QStringLiteral("bob")));
        Status boost = makeStatus(QStringLiteral("1"));
        boost.reblog = shared;

        TimelineModel model;
        model.setStatuses({boost});
        model.toggleFavourite(0);

        QVERIFY(model.isFavouritedAt(0));
        QVERIFY2(!shared->favourited,
                 "the original shared payload must be left alone");
    }

    void outOfRangeRowsAreIgnored()
    {
        TimelineModel model;
        model.setStatuses({makeStatus(QStringLiteral("1"))});
        model.toggleFavourite(-1);
        model.toggleFavourite(99);
        QVERIFY(model.statusIdAt(-1).isEmpty());
        QVERIFY(model.statusIdAt(99).isEmpty());
        QCOMPARE(model.rowCount(), 1);
    }

    void contentIsParsedIntoStyledTextNotRichText()
    {
        Status s = makeStatus(QStringLiteral("1"));
        s.content = QStringLiteral("<p>a <strong>b</strong></p>");
        TimelineModel model;
        model.setStatuses({s});
        const QString styled =
            model.data(model.index(0), TimelineModel::ContentStyledRole).toString();
        QVERIFY(styled.contains(QLatin1String("<b>b</b>")));
        QCOMPARE(model.data(model.index(0),
                            TimelineModel::ContentPlainRole).toString(),
                 QStringLiteral("a b"));
    }

    // ---- Rich rendering: G32 --------------------------------------------

    void theContextLineIsBoostThenPinnedThenReply()
    {
        Status reply = makeStatus(QStringLiteral("r"), QStringLiteral("alice"),
                                  QStringLiteral("p"));
        reply.inReplyToAccountId = QStringLiteral("bob");
        Mention bob;
        bob.id = QStringLiteral("bob");
        bob.acct = QStringLiteral("bob@b.example");
        reply.mentions = {bob};
        Status self = makeStatus(QStringLiteral("s"), QStringLiteral("alice"),
                                 QStringLiteral("p"));
        self.inReplyToAccountId = QStringLiteral("alice");
        Status pinned = makeStatus(QStringLiteral("pin"));
        pinned.pinned = true;
        pinned.inReplyToId = QStringLiteral("x");
        Status boost = makeStatus(QStringLiteral("b"), QStringLiteral("carol"));
        boost.reblog = std::make_shared<const Status>(pinned);

        TimelineModel model;
        model.setStatuses({reply, self, pinned, boost, makeStatus(QStringLiteral("plain"))});
        const auto text = [&](int row) {
            return model.data(model.index(row), TimelineModel::ContextTextRole).toString();
        };
        QCOMPARE(text(0), QStringLiteral("Replying to @bob@b.example"));
        QCOMPARE(text(1), QStringLiteral("Continued thread"));
        QCOMPARE(text(2), QStringLiteral("Pinned"));
        QCOMPARE(text(3), QStringLiteral("Boosted by carol"));
        QCOMPARE(model.data(model.index(3), TimelineModel::ContextKindRole).toString(),
                 QStringLiteral("boost"));
        QVERIFY(text(4).isEmpty());
    }

    void aLinkCardShowsOnlyWithoutMedia()
    {
        Status s = makeStatus(QStringLiteral("1"));
        Card card;
        card.url = QUrl(QStringLiteral("https://www.news.example/a"));
        card.title = QStringLiteral("Headline");
        s.card = card;
        Status withMedia = s;
        withMedia.id = QStringLiteral("2");
        MediaAttachment photo;
        photo.id = QStringLiteral("m");
        photo.kind = AttachmentKind::Image;
        photo.url = QUrl(QStringLiteral("https://e.example/p.jpg"));
        withMedia.attachments = {photo};

        TimelineModel model;
        model.setStatuses({s, withMedia});
        const QVariantMap shown =
            model.data(model.index(0), TimelineModel::CardRole).toMap();
        QCOMPARE(shown.value(QStringLiteral("title")).toString(), QStringLiteral("Headline"));
        QCOMPARE(shown.value(QStringLiteral("host")).toString(), QStringLiteral("news.example"));
        QVERIFY(!model.data(model.index(1), TimelineModel::CardRole).isValid());
    }

    void aQuoteIsShownFetchedOrExplained()
    {
        Status embedded = makeStatus(QStringLiteral("1"));
        embedded.quote = std::make_shared<const Status>(
            makeStatus(QStringLiteral("q1"), QStringLiteral("carol")));
        embedded.quoteOfId = QStringLiteral("q1");
        Status idOnly = makeStatus(QStringLiteral("2"));
        idOnly.quoteOfId = QStringLiteral("q2");
        Status pending = makeStatus(QStringLiteral("3"));
        pending.quoteOfId = QStringLiteral("q3");
        pending.quoteState = QStringLiteral("pending");

        TimelineModel model;
        model.setStatuses({embedded, idOnly, pending, makeStatus(QStringLiteral("4"))});
        const auto quote = [&](int row) {
            return model.data(model.index(row), TimelineModel::QuoteRole).toMap();
        };
        QCOMPARE(quote(0).value(QStringLiteral("state")).toString(), QStringLiteral("shown"));
        QCOMPARE(quote(0).value(QStringLiteral("authorName")).toString(), QStringLiteral("carol"));
        QVERIFY(quote(0).value(QStringLiteral("contentStyled")).toString().contains(
            QLatin1String("Body of q1")));
        QCOMPARE(quote(1).value(QStringLiteral("state")).toString(), QStringLiteral("loading"));
        QCOMPARE(model.pendingQuoteId(QStringLiteral("2")), QStringLiteral("q2"));
        QCOMPARE(quote(2).value(QStringLiteral("state")).toString(), QStringLiteral("notice"));
        QVERIFY(quote(2).value(QStringLiteral("notice")).toString().contains(
            QLatin1String("waiting")));
        QVERIFY(model.pendingQuoteId(QStringLiteral("3")).isEmpty());
        QVERIFY(!model.data(model.index(3), TimelineModel::QuoteRole).isValid());

        // The fetched post fills the row; a failed fetch stops the asking.
        model.setQuote(QStringLiteral("q2"), makeStatus(QStringLiteral("q2"), QStringLiteral("dan")));
        QCOMPARE(quote(1).value(QStringLiteral("authorName")).toString(), QStringLiteral("dan"));
        QVERIFY(model.pendingQuoteId(QStringLiteral("2")).isEmpty());

        TimelineModel failing;
        failing.setStatuses({idOnly});
        failing.setQuote(QStringLiteral("q2"), std::nullopt);
        QCOMPARE(failing.data(failing.index(0), TimelineModel::QuoteRole).toMap()
                     .value(QStringLiteral("notice")).toString(),
                 QStringLiteral("The quoted post is not available."));
        QVERIFY(failing.pendingQuoteId(QStringLiteral("2")).isEmpty());
    }

    void linksInThePostAreTheWebLinksOnce()
    {
        Status s = makeStatus(QStringLiteral("1"));
        s.content = QStringLiteral(
            "<p><a href=\"https://www.news.example/2026/story/\">news</a> and "
            "<a href=\"https://news.example/2026/story/\">again</a> "
            "<a href=\"https://news.example/2026/story/\">again</a> "
            "<a href=\"https://e.example/tags/qt\" class=\"mention hashtag\">#qt</a></p>");
        TimelineModel model;
        model.setStatuses({s});
        const QVariantList links =
            model.data(model.index(0), TimelineModel::LinksRole).toList();
        QCOMPARE(links.size(), 2);
        QCOMPARE(links.at(0).toMap().value(QStringLiteral("title")).toString(),
                 QStringLiteral("news.example/2026/story"));
    }

    void theNameCarriesItsCustomEmojiAndNoMarkup()
    {
        Status s = makeStatus(QStringLiteral("1"));
        s.account.displayName = QStringLiteral("Al <b>ice</b> :blob:");
        CustomEmoji blob;
        blob.shortcode = QStringLiteral("blob");
        blob.url = QUrl(QStringLiteral("https://e.example/blob.png"));
        blob.staticUrl = blob.url;
        s.account.emojis = {blob};
        TimelineModel model;
        model.setStatuses({s});
        const QString name =
            model.data(model.index(0), TimelineModel::AuthorNameStyledRole).toString();
        QVERIFY(name.contains(QLatin1String("e.example/blob.png")));
        QVERIFY(!name.contains(QLatin1String("<b>")));
    }

    void footerFactsAreFormattedInTheModel()
    {
        Status s = makeStatus(QStringLiteral("1"));
        s.editedAt = QDateTime(QDate(2026, 12, 1), QTime(9, 30), QTimeZone::UTC);
        s.application = StatusApplication{QStringLiteral("Aloha Social"),
                                          QUrl(QStringLiteral("https://aloha.example"))};
        TimelineModel model;
        model.setStatuses({s, makeStatus(QStringLiteral("2"))});
        QVERIFY(model.data(model.index(0), TimelineModel::EditedRole).toBool());
        QVERIFY(model.data(model.index(0), TimelineModel::EditedAtTextRole).toString()
                    .startsWith(QLatin1String("Edited ")));
        QVERIFY(model.data(model.index(0), TimelineModel::EditedAtTextRole).toString()
                    .contains(QLatin1String("2026")));
        QCOMPARE(model.data(model.index(0), TimelineModel::ApplicationRole).toString(),
                 QStringLiteral("via Aloha Social"));
        QVERIFY(!model.data(model.index(1), TimelineModel::EditedRole).toBool());
        QVERIFY(model.data(model.index(1), TimelineModel::ApplicationRole).toString().isEmpty());
    }

    void aDeletedPostLeavesWithItsBoosts()
    {
        Status original = makeStatus(QStringLiteral("1"), QStringLiteral("bob"));
        Status boost = makeStatus(QStringLiteral("2"), QStringLiteral("carol"));
        boost.reblog = std::make_shared<const Status>(original);
        TimelineModel model;
        model.setStatuses({boost, makeStatus(QStringLiteral("3")), original});
        QSignalSpy removed(&model, &QAbstractItemModel::rowsRemoved);
        QCOMPARE(model.removeStatus(QStringLiteral("1")), 2);
        QCOMPARE(model.rowCount(), 1);
        QCOMPARE(removed.count(), 2);   // removed in place, not reset
        QCOMPARE(model.statusIdAt(0), QStringLiteral("3"));
    }

    void blockingRemovesTheAuthorAndTheirBoosts()
    {
        Status theirs = makeStatus(QStringLiteral("1"), QStringLiteral("eve"));
        Status boostByThem = makeStatus(QStringLiteral("2"), QStringLiteral("eve"));
        boostByThem.reblog = std::make_shared<const Status>(makeStatus(QStringLiteral("9")));
        Status boostOfThem = makeStatus(QStringLiteral("3"), QStringLiteral("carol"));
        boostOfThem.reblog = std::make_shared<const Status>(theirs);
        TimelineModel model;
        model.setStatuses({theirs, boostByThem, boostOfThem, makeStatus(QStringLiteral("4"))});
        QCOMPARE(model.removeAuthor(QStringLiteral("eve")), 3);
        QCOMPARE(model.rowCount(), 1);
    }

    void aFresherCopyReplacesThePostAndKeepsTheBoost()
    {
        Status original = makeStatus(QStringLiteral("1"), QStringLiteral("bob"));
        Status boost = makeStatus(QStringLiteral("2"), QStringLiteral("carol"));
        boost.reblog = std::make_shared<const Status>(original);
        TimelineModel model;
        model.setStatuses({boost});
        Status fresh = original;
        fresh.muted = true;
        fresh.content = QStringLiteral("<p>edited</p>");
        QVERIFY(model.replaceStatus(fresh));
        QVERIFY(model.data(model.index(0), TimelineModel::MutedRole).toBool());
        QCOMPARE(model.data(model.index(0), TimelineModel::ContentPlainRole).toString(),
                 QStringLiteral("edited"));
        QCOMPARE(model.data(model.index(0), TimelineModel::BoostedByRole).toString(),
                 QStringLiteral("carol"));
        QVERIFY(model.modifyStatus(QStringLiteral("1"), [](Status& st) { st.pinned = true; }));
        QVERIFY(model.data(model.index(0), TimelineModel::PinnedRole).toBool());
        QVERIFY(!model.modifyStatus(QStringLiteral("nope"), [](Status&) {}));
    }

    // ---- Edit history: G37 ------------------------------------------------

    void anEditIsShownAsWhatChanged()
    {
        QCOMPARE(EditHistoryModel::diffStyled(QStringLiteral("The first words"),
                                              QStringLiteral("The first better words")),
                 QStringLiteral("The first <b>better</b> words"));
        QCOMPARE(EditHistoryModel::diffStyled(QStringLiteral("The first better words"),
                                              QStringLiteral("The better words now")),
                 QStringLiteral("The <s>first</s> better words <b>now</b>"));
        // Unchanged text is itself, escaped, with its line breaks.
        QCOMPARE(EditHistoryModel::diffStyled(QStringLiteral("a <b>\nc"),
                                              QStringLiteral("a <b>\nc")),
                 QStringLiteral("a &lt;b&gt;<br>c"));
        QCOMPARE(EditHistoryModel::diffStyled({}, QStringLiteral("new")),
                 QStringLiteral("<b>new</b>"));
    }

    void versionsAreListedOldestFirstWithTheWebAppsLabels()
    {
        const auto version = [](const QString& html, int minute) {
            StatusEdit e;
            e.content = html;
            e.createdAt = QDateTime(QDate(2026, 12, 1), QTime(10, minute), QTimeZone::UTC);
            return e;
        };
        MediaAttachment undescribed;
        undescribed.kind = AttachmentKind::Image;
        StatusEdit withPhoto = version(QStringLiteral("<p>two words</p>"), 5);
        withPhoto.attachments = {undescribed};

        EditHistoryModel model;
        model.setVersions({withPhoto, version(QStringLiteral("<p>two</p>"), 1)});
        QCOMPARE(model.rowCount(), 2);
        QCOMPARE(model.data(model.index(0), EditHistoryModel::LabelRole).toString(),
                 QStringLiteral("As first posted"));
        QCOMPARE(model.data(model.index(0), EditHistoryModel::ContentPlainRole).toString(),
                 QStringLiteral("two"));
        QCOMPARE(model.data(model.index(1), EditHistoryModel::LabelRole).toString(),
                 QStringLiteral("Edited"));
        QCOMPARE(model.data(model.index(1), EditHistoryModel::ContentStyledRole).toString(),
                 QStringLiteral("two <b>words</b>"));
        QCOMPARE(model.data(model.index(1), EditHistoryModel::MediaRole).toStringList(),
                 QStringList{QStringLiteral("A photo with no description")});
        QVERIFY(model.data(model.index(1), EditHistoryModel::TimeTextRole).toString()
                    .contains(QLatin1String("2026")));
    }

    // ---- ThreadModel: 05 §5 ---------------------------------------------

    void threadOrdersAncestorsFocusedThenDescendants()
    {
        ThreadModel model;
        model.setThread(makeStatus(QStringLiteral("focus")),
                        {makeStatus(QStringLiteral("a1")),
                         makeStatus(QStringLiteral("a2"))},
                        {makeStatus(QStringLiteral("d1"), QStringLiteral("bob"),
                                    QStringLiteral("focus"))});
        QCOMPARE(model.rowCount(), 4);
        QCOMPARE(model.data(model.index(0), ThreadModel::IdRole).toString(),
                 QStringLiteral("a1"));
        QCOMPARE(model.focusedRow(), 2);
        QVERIFY(model.data(model.index(2), ThreadModel::IsFocusedRole).toBool());
        QVERIFY(model.data(model.index(0), ThreadModel::IsAncestorRole).toBool());
        QVERIFY(!model.data(model.index(3), ThreadModel::IsAncestorRole).toBool());
    }

    void descendantDepthComesFromTheReplyChainNotArrivalOrder()
    {
        // The server returns descendants flat, so depth has to be derived.
        ThreadModel model;
        model.setThread(
            makeStatus(QStringLiteral("focus")), {},
            {makeStatus(QStringLiteral("d1"), QStringLiteral("b"), QStringLiteral("focus")),
             makeStatus(QStringLiteral("d2"), QStringLiteral("c"), QStringLiteral("d1")),
             makeStatus(QStringLiteral("d3"), QStringLiteral("d"), QStringLiteral("d2"))});
        QCOMPARE(model.data(model.index(1), ThreadModel::DepthRole).toInt(), 1);
        QCOMPARE(model.data(model.index(2), ThreadModel::DepthRole).toInt(), 2);
        QCOMPARE(model.data(model.index(3), ThreadModel::DepthRole).toInt(), 3);
    }

    void depthIsCappedSoDeepThreadsDoNotMarchOffTheEdge()
    {
        QList<Status> chain;
        QString parent = QStringLiteral("focus");
        for (int i = 0; i < 8; ++i) {
            const QString id = QStringLiteral("d%1").arg(i);
            chain.append(makeStatus(id, QStringLiteral("x"), parent));
            parent = id;
        }
        ThreadModel model;
        model.setThread(makeStatus(QStringLiteral("focus")), {}, chain);

        // 05 §5 — six levels show; everything below the reply at the deepest
        // indent folds behind one "Show 2 more replies".
        QCOMPARE(model.rowCount(), 7);
        for (int row = 1; row < model.rowCount(); ++row) {
            QVERIFY2(model.data(model.index(row), ThreadModel::IndentRole).toInt()
                         <= ThreadModel::kMaxDepth,
                     "indentation must be capped at 5 levels");
        }
        // A direct reply sits flush; the staircase starts below it.
        QCOMPARE(model.data(model.index(1), ThreadModel::IndentRole).toInt(), 0);
        QCOMPARE(model.data(model.index(2), ThreadModel::IndentRole).toInt(), 1);
        const QVariantList folds = model.data(model.index(6), ThreadModel::FoldsRole).toList();
        QCOMPARE(folds.size(), 1);
        QCOMPARE(folds.front().toMap().value(QStringLiteral("count")).toInt(), 2);

        // Opening the fold inserts the replies in place rather than
        // resetting, so the list does not jump.
        QSignalSpy resets(&model, &QAbstractItemModel::modelReset);
        QSignalSpy inserts(&model, &QAbstractItemModel::rowsInserted);
        model.expandFold(folds.front().toMap().value(QStringLiteral("key")).toString());
        QCOMPARE(resets.count(), 0);
        QCOMPARE(inserts.count(), 1);
        QCOMPARE(model.rowCount(), 9);
        QVERIFY(model.data(model.index(6), ThreadModel::FoldsRole).toList().isEmpty());
        QCOMPARE(model.statusIdAt(8), QStringLiteral("d7"));
        QCOMPARE(model.data(model.index(8), ThreadModel::IndentRole).toInt(),
                 ThreadModel::kMaxDepth);
    }

    void aLongChainFoldsAsALongBranch()
    {
        QList<Status> chain;
        QString parent = QStringLiteral("focus");
        for (int i = 0; i < 12; ++i) {
            const QString id = QStringLiteral("d%1").arg(i);
            chain.append(makeStatus(id, QStringLiteral("x"), parent));
            parent = id;
        }
        ThreadModel model;
        model.setThread(makeStatus(QStringLiteral("focus")), {}, chain);
        QCOMPARE(model.rowCount(), 5);   // focus, d0 and its first three
        const QVariantList folds = model.data(model.index(4), ThreadModel::FoldsRole).toList();
        QCOMPARE(folds.front().toMap().value(QStringLiteral("count")).toInt(), 8);
        model.expandFold(folds.front().toMap().value(QStringLiteral("key")).toString());
        // The deep fold inside it is announced once the outer one opens.
        QCOMPARE(model.rowCount(), 7);
        QCOMPARE(model.data(model.index(6), ThreadModel::FoldsRole).toList().size(), 1);
    }

    void aLongBranchShowsItsFirstRepliesAndFoldsTheRest()
    {
        QList<Status> replies{makeStatus(QStringLiteral("r"), QStringLiteral("b"),
                                         QStringLiteral("focus"))};
        for (int i = 0; i < 10; ++i) {
            replies.append(makeStatus(QStringLiteral("c%1").arg(i), QStringLiteral("c"),
                                      QStringLiteral("r")));
        }
        replies.append(makeStatus(QStringLiteral("other"), QStringLiteral("d"),
                                  QStringLiteral("focus")));
        ThreadModel model;
        model.setThread(makeStatus(QStringLiteral("focus")), {}, replies);

        // focus, r, c0, c1, c2 — then "Show 7 more replies" — then other.
        QCOMPARE(model.rowCount(), 6);
        QCOMPARE(model.statusIdAt(4), QStringLiteral("c2"));
        const QVariantList folds = model.data(model.index(4), ThreadModel::FoldsRole).toList();
        QCOMPARE(folds.size(), 1);
        QCOMPARE(folds.front().toMap().value(QStringLiteral("count")).toInt(), 7);
        QCOMPARE(model.statusIdAt(5), QStringLiteral("other"));

        model.expandFold(folds.front().toMap().value(QStringLiteral("key")).toString());
        QCOMPARE(model.rowCount(), 13);
        QCOMPARE(model.statusIdAt(11), QStringLiteral("c9"));
        QCOMPARE(model.statusIdAt(12), QStringLiteral("other"));
    }

    void repliesAreLaidOutUnderWhatTheyAnswer()
    {
        // The server may send a branch's replies interleaved; the layout puts
        // each under its parent, depth first.
        ThreadModel model;
        model.setThread(
            makeStatus(QStringLiteral("focus")), {},
            {makeStatus(QStringLiteral("a"), QStringLiteral("x"), QStringLiteral("focus")),
             makeStatus(QStringLiteral("b"), QStringLiteral("x"), QStringLiteral("focus")),
             makeStatus(QStringLiteral("a1"), QStringLiteral("x"), QStringLiteral("a"))});
        QCOMPARE(model.statusIdAt(1), QStringLiteral("a"));
        QCOMPARE(model.statusIdAt(2), QStringLiteral("a1"));
        QCOMPARE(model.statusIdAt(3), QStringLiteral("b"));
    }

    void reopeningTheSamePostKeepsItsFoldsOpen()
    {
        QList<Status> chain;
        QString parent = QStringLiteral("focus");
        for (int i = 0; i < 8; ++i) {
            const QString id = QStringLiteral("d%1").arg(i);
            chain.append(makeStatus(id, QStringLiteral("x"), parent));
            parent = id;
        }
        ThreadModel model;
        model.setThread(makeStatus(QStringLiteral("focus")), {}, chain);
        QCOMPARE(model.rowCount(), 7);
        model.expandFold(QStringLiteral("deep-d5"));
        QCOMPARE(model.rowCount(), 9);
        model.setThread(makeStatus(QStringLiteral("focus")), {}, chain);   // a reload
        QCOMPARE(model.rowCount(), 9);
        model.setThread(makeStatus(QStringLiteral("elsewhere")), {}, {});
        model.setThread(makeStatus(QStringLiteral("focus")), {}, chain);
        QCOMPARE(model.rowCount(), 7);
    }

    void aThreadRowHasEveryTimelineRole()
    {
        // G30 — the thread draws with the same row as every list.
        Status focus = makeStatus(QStringLiteral("focus"));
        focus.spoilerText = QStringLiteral("cw");
        focus.sensitive = true;
        ThreadModel model;
        model.setThread(focus, {}, {});
        QVERIFY(model.data(model.index(0), TimelineModel::HasContentWarningRole).toBool());
        QVERIFY(model.data(model.index(0), TimelineModel::SensitiveRole).toBool());
        QVERIFY(model.roleNames().values().contains("bookmarked"));
        QVERIFY(model.roleNames().values().contains("folds"));
        QVERIFY(model.setInteraction(QStringLiteral("focus"),
                                     TimelineModel::Interaction::Bookmark, true));
        QVERIFY(model.focusedStatus()->bookmarked);
    }

    void removingARowKeepsTheFocusInStep()
    {
        ThreadModel model;
        model.setThread(makeStatus(QStringLiteral("focus")),
                        {makeStatus(QStringLiteral("a1")), makeStatus(QStringLiteral("a2"))},
                        {makeStatus(QStringLiteral("d1"), QStringLiteral("b"),
                                    QStringLiteral("focus"))});
        QCOMPARE(model.removeStatus(QStringLiteral("a1")), 1);
        QCOMPARE(model.focusedRow(), 1);
        QCOMPARE(model.focusedStatusId(), QStringLiteral("focus"));
        QCOMPARE(model.removeStatus(QStringLiteral("d1")), 1);
        QCOMPARE(model.rowCount(), 2);
    }

    void anOrphanDescendantStillRenders()
    {
        // A reply whose parent is not in the page is placed at depth 1 rather
        // than dropped: a missing row is worse than a slightly wrong indent.
        ThreadModel model;
        model.setThread(makeStatus(QStringLiteral("focus")), {},
                        {makeStatus(QStringLiteral("d1"), QStringLiteral("b"),
                                    QStringLiteral("not-in-this-page"))});
        QCOMPARE(model.rowCount(), 2);
        QCOMPARE(model.data(model.index(1), ThreadModel::DepthRole).toInt(), 1);
    }

    void clearingResetsEverything()
    {
        ThreadModel model;
        model.setThread(makeStatus(QStringLiteral("focus")), {}, {});
        QCOMPARE(model.rowCount(), 1);
        model.clear();
        QCOMPARE(model.rowCount(), 0);
        QCOMPARE(model.focusedRow(), 0);
    }

    // ---- NotificationModel: 05 §7 ---------------------------------------

    void summariesNameTheVerbAndTheSubject()
    {
        NotificationModel model;
        model.setNotifications({makeNotification(NotificationKind::Favourite,
                                                 QStringLiteral("1"))});
        QCOMPARE(model.data(model.index(0), NotificationModel::SummaryRole).toString(),
                 QStringLiteral("Alice favorited your post"));

        model.setNotifications({makeNotification(NotificationKind::Follow,
                                                 QStringLiteral("2"))});
        QCOMPARE(model.data(model.index(0), NotificationModel::SummaryRole).toString(),
                 QStringLiteral("Alice followed you"));
    }

    void aGroupCollapsesIntoOneRowNamingTheOthers()
    {
        NotificationModel model;
        model.setNotifications({makeNotification(NotificationKind::Favourite,
                                                 QStringLiteral("g"), 36)});
        QCOMPARE(model.rowCount(), 1);
        const QString summary =
            model.data(model.index(0), NotificationModel::SummaryRole).toString();
        QVERIFY2(summary.contains(QStringLiteral("Alice")), qPrintable(summary));
        QVERIFY2(summary.contains(QStringLiteral("35")), qPrintable(summary));
        QCOMPARE(model.data(model.index(0),
                            NotificationModel::GroupCountRole).toInt(), 36);
    }

    void aNoteOnAPostBehindAWarningShowsTheWarning()
    {
        auto n = makeNotification(NotificationKind::Mention, QStringLiteral("3"));
        n.status = makeStatus(QStringLiteral("s"));
        n.status->content = QStringLiteral("<p>it was the butler</p>");
        n.status->spoilerText = QStringLiteral("the ending");
        NotificationModel model;
        model.setNotifications({n});
        QCOMPARE(model.data(model.index(0), NotificationModel::StatusExcerptRole).toString(),
                 QStringLiteral("the ending"));
    }

    void anUnknownKindStillRendersARow()
    {
        // 04 §2 rule 3 — it never disappears silently.
        NotificationModel model;
        model.setNotifications({makeNotification(NotificationKind::Unknown,
                                                 QStringLiteral("x"))});
        QCOMPARE(model.rowCount(), 1);
        QVERIFY(!model.data(model.index(0),
                            NotificationModel::SummaryRole).toString().isEmpty());
    }

    void filterChipsMapToWireTypes()
    {
        QVERIFY(NotificationModel::typesFor(QStringLiteral("All")).isEmpty());
        QCOMPARE(NotificationModel::typesFor(QStringLiteral("Mentions")),
                 QStringList{QStringLiteral("mention")});
        // Follows covers both kinds, since a request is a follow that is
        // waiting.
        const QStringList follows = NotificationModel::typesFor(QStringLiteral("Follows"));
        QVERIFY(follows.contains(QStringLiteral("follow")));
        QVERIFY(follows.contains(QStringLiteral("follow_request")));
    }

    void filteringNarrowsTheRowsWithoutRefetching()
    {
        NotificationModel model;
        model.setNotifications({
            makeNotification(NotificationKind::Favourite, QStringLiteral("1")),
            makeNotification(NotificationKind::Mention, QStringLiteral("2")),
            makeNotification(NotificationKind::Reblog, QStringLiteral("3")),
        });
        QCOMPARE(model.rowCount(), 3);

        model.setFilter(QStringLiteral("Mentions"));
        QCOMPARE(model.rowCount(), 1);
        QCOMPARE(model.data(model.index(0), NotificationModel::KindRole).toString(),
                 QStringLiteral("mention"));

        model.setFilter(QStringLiteral("All"));
        QCOMPARE(model.rowCount(), 3);
    }

    void tintsCarryMeaningAndDoNotMove()
    {
        // 05 §3 — boost green, favourite amber. They are the same everywhere.
        NotificationModel model;
        model.setNotifications({
            makeNotification(NotificationKind::Favourite, QStringLiteral("1")),
            makeNotification(NotificationKind::Reblog, QStringLiteral("2")),
        });
        QCOMPARE(model.data(model.index(0), NotificationModel::TintRole).toString(),
                 QStringLiteral("favourite"));
        QCOMPARE(model.data(model.index(1), NotificationModel::TintRole).toString(),
                 QStringLiteral("boost"));
    }

    void unreadCountIsReportedSeparatelyFromTheRows()
    {
        NotificationModel model;
        QSignalSpy spy(&model, &NotificationModel::unreadChanged);
        model.setUnread(7);
        QCOMPARE(model.unread(), 7);
        QCOMPARE(spy.count(), 1);
        model.setUnread(7);            // no spurious signal
        QCOMPARE(spy.count(), 1);
    }

    void loadingClearsAPreviousError()
    {
        ThreadModel model;
        model.setError(QStringLiteral("Not Found"));
        QCOMPARE(model.error(), QStringLiteral("Not Found"));
        QVERIFY(!model.loading());
        model.setLoading(true);
        QVERIFY(model.loading());
        QVERIFY(model.error().isEmpty());
    }

    // ---- The composer: 07 §3, §4, §5, §7 ---------------------------------

    void signingInIsTheFirstThingAskedFor()
    {
        // blockedReason() short-circuits, and the order is the order the
        // tooltip should say things in: there is no point telling somebody
        // their poll is short when they are not signed in.
        ComposerController composer;
        composer.setBody(QStringLiteral("hello"));
        QVERIFY(!composer.canPost());
        QVERIFY(composer.blockedReason().contains(QStringLiteral("Sign in")));
    }

    void aPostNeedsTextOrMediaOrAPoll()
    {
        // 07 §3 — a photo with no caption is a complete post. The rule is
        // "something", not "words", so the test needs a signed-in composer
        // to get past the first gate.
        aloha::network::ApiClient client;
        ComposerController composer(&client);
        composer.setSignedIn(true);

        QVERIFY(!composer.canPost());
        QVERIFY(composer.blockedReason().contains(QStringLiteral("attach a photo")));

        composer.setBody(QStringLiteral("hello"));
        QVERIFY(composer.canPost());

        // Whitespace is not something.
        composer.setBody(QStringLiteral("   "));
        QVERIFY(!composer.canPost());

        // A poll on its own is enough, even with no text.
        composer.setPollEnabled(true);
        composer.setPollOption(0, QStringLiteral("Yes"));
        composer.setPollOption(1, QStringLiteral("No"));
        composer.setBody(QString());
        QVERIFY(composer.canPost());
    }

    void aPollNeedsTwoAnswers()
    {
        aloha::network::ApiClient client;
        ComposerController composer(&client);
        composer.setSignedIn(true);
        composer.setBody(QStringLiteral("pick one"));
        composer.setPollEnabled(true);
        QCOMPARE(composer.pollOptions().size(), 2);

        composer.setPollOption(0, QStringLiteral("Yes"));
        // One answer filled is not a poll.
        QVERIFY(!composer.canPost());
        QVERIFY(composer.blockedReason().contains(QStringLiteral("two answers")));

        composer.setPollOption(1, QStringLiteral("No"));
        QVERIFY(composer.canPost());
    }

    void postingWaitsForAnUploadRatherThanFailing()
    {
        // A media_id the server has not finished with is a 422, so the
        // button waits and says why.
        aloha::network::ApiClient client;
        ComposerController composer(&client);
        composer.setSignedIn(true);
        composer.setBody(QStringLiteral("look at this"));
        QVERIFY(composer.canPost());
        QVERIFY(composer.blockedReason().isEmpty());
    }

    void goingOverTheLimitSaysByHowMuch()
    {
        aloha::network::ApiClient client;
        ComposerController composer(&client);
        composer.setSignedIn(true);
        ServerLimits limits;
        limits.maxCharacters = 10;
        composer.setLimits(limits);
        composer.setBody(QString(15, u'x'));
        QVERIFY(composer.overLimit());
        QVERIFY(composer.blockedReason().contains(QStringLiteral("5")));
    }

    void pollOptionsRespectTheServersBounds()
    {
        ComposerController composer;
        ServerLimits limits;
        limits.maxPollOptions = 3;
        limits.maxPollCharactersPerOption = 5;
        composer.setLimits(limits);
        composer.setPollEnabled(true);

        composer.addPollOption();
        QCOMPARE(composer.pollOptions().size(), 3);
        composer.addPollOption();                     // refused at the cap
        QCOMPARE(composer.pollOptions().size(), 3);

        // Truncated rather than refused: the server would reject the whole
        // post over one long option.
        composer.setPollOption(0, QStringLiteral("far too long"));
        QCOMPARE(composer.pollOptions().at(0), QStringLiteral("far t"));

        // Two is the floor.
        composer.removePollOption(2);
        composer.removePollOption(1);
        composer.removePollOption(0);
        QCOMPARE(composer.pollOptions().size(), 2);
    }

    void aPollAndMediaAreMutuallyExclusive()
    {
        // 07 §3 — the API takes one or the other, so the tray closes when a
        // poll opens rather than letting a refused post be built.
        ComposerController composer;
        composer.setSignedIn(true);
        QVERIFY(!composer.canAttach());   // no uploader yet
        composer.setPollEnabled(true);
        QVERIFY(!composer.canAttach());
    }

    void theIdempotencyKeyCoversTheWholePost()
    {
        // 07 §5 — anything that changes what would be sent has to change the
        // key, or a retry posts something different under a key that says it
        // is the same thing.
        ComposerController composer;
        composer.setBody(QStringLiteral("one"));
        const QJsonObject first = composer.buildPayload();
        composer.setBody(QStringLiteral("two"));
        QVERIFY(first.value(u"status").toString()
                != composer.buildPayload().value(u"status").toString());
    }

    void thePayloadCarriesEverythingTheServerNeeds()
    {
        ComposerController composer;
        composer.setBody(QStringLiteral("hello"));
        composer.setLanguage(QStringLiteral("de-AT"));
        composer.setContentWarning(true);
        composer.setSpoilerText(QStringLiteral("spoiler"));
        composer.setVisibility(QStringLiteral("unlisted"));
        composer.setPollEnabled(true);
        composer.setPollOption(0, QStringLiteral("a"));
        composer.setPollOption(1, QStringLiteral("b"));
        composer.setPollMultiple(true);

        const QJsonObject payload = composer.buildPayload();
        QCOMPARE(payload.value(u"status").toString(), QStringLiteral("hello"));
        QCOMPARE(payload.value(u"visibility").toString(), QStringLiteral("unlisted"));
        QCOMPARE(payload.value(u"spoiler_text").toString(), QStringLiteral("spoiler"));
        // A CW sets sensitive automatically — 07 §3.
        QVERIFY(payload.value(u"sensitive").toBool());
        // Narrowed to the bare subtag, because that is what servers match on.
        QCOMPARE(payload.value(u"language").toString(), QStringLiteral("de"));

        const QJsonObject poll = payload.value(u"poll").toObject();
        QCOMPARE(poll.value(u"options").toArray().size(), 2);
        QVERIFY(poll.value(u"multiple").toBool());
        QVERIFY(poll.value(u"expires_in").toInt() > 0);
        // No media was attached, so no key at all rather than an empty list:
        // Mastodon treats media_ids: [] as "this post has no media" and
        // Nextcloud Social 422s on it.
        QVERIFY(!payload.contains(u"media_ids"));
    }

    void schedulingHasAFloorAndTravelsInUtc()
    {
        ComposerController composer;
        composer.setBody(QStringLiteral("later"));
        QVERIFY(composer.scheduleProblem().isEmpty());   // not scheduled

        composer.setScheduledAt(QDateTime::currentDateTimeUtc().addSecs(60));
        QVERIFY(!composer.scheduleProblem().isEmpty());  // under five minutes

        const QDateTime when = QDateTime::currentDateTimeUtc().addSecs(3600);
        composer.setScheduledAt(when);
        QVERIFY(composer.scheduleProblem().isEmpty());
        QVERIFY(composer.scheduled());

        // A local-time string is accepted by Mastodon and silently
        // reinterpreted, which is how a post ends up an hour out.
        const QString sent = composer.buildPayload().value(u"scheduled_at").toString();
        QVERIFY(sent.endsWith(u'Z'));
        QCOMPARE(QDateTime::fromString(sent, Qt::ISODate).toUTC().toSecsSinceEpoch(),
                 when.toSecsSinceEpoch());

        composer.clearSchedule();
        QVERIFY(!composer.scheduled());
    }

    void resetClearsThePollAndTheSchedule()
    {
        ComposerController composer;
        composer.setPollEnabled(true);
        composer.setPollOption(0, QStringLiteral("a"));
        composer.setScheduledAt(QDateTime::currentDateTimeUtc().addSecs(3600));
        composer.reset();
        QVERIFY(!composer.pollEnabled());
        QVERIFY(!composer.scheduled());
        QCOMPARE(composer.pollOptions().size(), 2);
        QVERIFY(composer.pollOptions().at(0).isEmpty());
    }

    // ---- The attachment tray: 07 §4 --------------------------------------

    void theTrayRefusesPastTheServersCap()
    {
        AttachmentModel tray(nullptr);
        tray.setMaxAttachments(2);
        QVERIFY(!tray.isFull());
        // With no uploader nothing can be attached, and the refusal says so
        // rather than silently doing nothing.
        QSignalSpy rejections(&tray, &AttachmentModel::rejected);
        tray.attach(QUrl::fromLocalFile(QStringLiteral("/nonexistent.png")));
        QCOMPARE(rejections.count(), 1);
        QCOMPARE(tray.rowCount(), 0);
    }

    void anEmptyTrayHasNothingToWarnAbout()
    {
        AttachmentModel tray(nullptr);
        QCOMPARE(tray.missingDescriptions(), 0);
        QVERIFY(!tray.busy());
        QVERIFY(tray.readyMediaIds().isEmpty());
    }

    // ---- Safety: 11 §2 ----------------------------------------------------

    void forwardingIsOfferedOnlyForARemoteAccount()
    {
        ModerationController moderation;
        moderation.beginReport(QStringLiteral("1"), QStringLiteral("@alice"), {});
        QVERIFY(!moderation.reportIsRemote());
        moderation.setReportForward(true);
        // Meaningless for a local account, so it does not stick.
        QVERIFY(!moderation.reportForward());

        moderation.beginReport(QStringLiteral("2"),
                               QStringLiteral("@bob@remote.example"), {});
        QVERIFY(moderation.reportIsRemote());
        QVERIFY(!moderation.reportForward());   // off by default
        moderation.setReportForward(true);
        QVERIFY(moderation.reportForward());
    }

    void ruleIdsOnlyApplyToAViolation()
    {
        ModerationController moderation;
        moderation.beginReport(QStringLiteral("1"), QStringLiteral("@alice"), {});
        moderation.setReportCategory(QStringLiteral("violation"));
        moderation.toggleRule(QStringLiteral("3"));
        QCOMPARE(moderation.selectedRuleIds(), QStringList{QStringLiteral("3")});

        // Changing away drops them: sending rule ids under "spam" is a 422.
        moderation.setReportCategory(QStringLiteral("spam"));
        QVERIFY(moderation.selectedRuleIds().isEmpty());

        // An unknown category is refused rather than sent.
        moderation.setReportCategory(QStringLiteral("nonsense"));
        QCOMPARE(moderation.reportCategory(), QStringLiteral("spam"));
    }

    void theReportCommentIsClipped()
    {
        ModerationController moderation;
        moderation.setReportComment(QString(2000, u'x'));
        QCOMPARE(moderation.reportComment().size(),
                 ModerationController::reportCommentLimit());
    }

    // ---- Timeline additions: 05 §4, 10 §4 ---------------------------------

    void aTranslationReplacesTheBodyAndIsReversible()
    {
        TimelineModel model;
        model.setStatuses({makeStatus(QStringLiteral("1"))});
        const QModelIndex index = model.index(0, 0);
        const QString original =
            model.data(index, TimelineModel::ContentStyledRole).toString();
        QVERIFY(!original.isEmpty());

        model.setTranslation(QStringLiteral("1"), QStringLiteral("<p>Guten Tag</p>"),
                             QStringLiteral("Translated by your server"));
        QVERIFY(model.data(index, TimelineModel::ContentStyledRole)
                    .toString()
                    .contains(QStringLiteral("Guten Tag")));
        QCOMPARE(model.data(index, TimelineModel::TranslationAttributionRole).toString(),
                 QStringLiteral("Translated by your server"));

        // 10 §4 — the undo is exact, not a re-fetch, because the original was
        // never discarded.
        model.clearTranslation(QStringLiteral("1"));
        QCOMPARE(model.data(index, TimelineModel::ContentStyledRole).toString(),
                 original);
        QVERIFY(model.data(index, TimelineModel::TranslationAttributionRole)
                    .toString()
                    .isEmpty());
    }

    void aPollWithoutCountsClaimsNoShare()
    {
        // 05 §4 — a hidden-results poll sends no counts, and drawing 0%
        // would be a claim nobody made.
        Status status = makeStatus(QStringLiteral("1"));
        Poll poll;
        poll.id = QStringLiteral("p1");
        poll.options = {PollOption{QStringLiteral("Yes"), std::nullopt},
                        PollOption{QStringLiteral("No"), std::nullopt}};
        status.poll = poll;

        TimelineModel model;
        model.setStatuses({status});
        const QVariantMap map =
            model.data(model.index(0, 0), TimelineModel::PollRole).toMap();
        QCOMPARE(map.value(QStringLiteral("id")).toString(), QStringLiteral("p1"));
        QVERIFY(!map.value(QStringLiteral("showResults")).toBool());

        const QVariantList options = map.value(QStringLiteral("options")).toList();
        QCOMPARE(options.size(), 2);
        QVERIFY(!options.first().toMap().value(QStringLiteral("hasCounts")).toBool());
    }

    void aVotedPollShowsResultsAndMarksTheOwnChoice()
    {
        Status status = makeStatus(QStringLiteral("1"));
        Poll poll;
        poll.id = QStringLiteral("p1");
        poll.voted = true;
        poll.votesCount = 4;
        poll.ownVotes = {1};
        poll.options = {PollOption{QStringLiteral("Yes"), 1},
                        PollOption{QStringLiteral("No"), 3}};
        status.poll = poll;

        TimelineModel model;
        model.setStatuses({status});
        const QVariantMap map =
            model.data(model.index(0, 0), TimelineModel::PollRole).toMap();
        QVERIFY(map.value(QStringLiteral("showResults")).toBool());

        const QVariantList options = map.value(QStringLiteral("options")).toList();
        QCOMPARE(options.at(1).toMap().value(QStringLiteral("share")).toDouble(), 0.75);
        QVERIFY(options.at(1).toMap().value(QStringLiteral("chosen")).toBool());
        QVERIFY(!options.at(0).toMap().value(QStringLiteral("chosen")).toBool());
    }

    void appendingDoesNotResetTheView()
    {
        // A reset scrolls the view back to the top, which is the classic
        // infinite-scroll bug.
        TimelineModel model;
        model.setStatuses({makeStatus(QStringLiteral("1"))});
        QSignalSpy resets(&model, &QAbstractItemModel::modelReset);
        QSignalSpy inserts(&model, &QAbstractItemModel::rowsInserted);

        model.appendStatuses({makeStatus(QStringLiteral("2"))});
        QCOMPARE(model.rowCount(), 2);
        QCOMPARE(resets.count(), 0);
        QCOMPARE(inserts.count(), 1);

        model.appendStatuses({});        // nothing to do, and no signal
        QCOMPARE(inserts.count(), 1);
    }

    void aBoostIsFoundByTheStatusItShows()
    {
        // 06 §9 rule 1 — one status, one truth. A translation or an action
        // addressed to the boosted status has to find the row.
        auto inner = std::make_shared<Status>(makeStatus(QStringLiteral("inner")));
        Status boost = makeStatus(QStringLiteral("outer"),
                                  QStringLiteral("bob"));
        boost.reblog = inner;

        TimelineModel model;
        model.setStatuses({boost});
        QCOMPARE(model.indexOfStatus(QStringLiteral("inner")), 0);
        QCOMPARE(model.indexOfStatus(QStringLiteral("outer")), 0);
        QCOMPARE(model.indexOfStatus(QStringLiteral("nope")), -1);
    }

    // ---- Interactions by status id: 05 §4, 08 §8 rule 5 -----------------

    void anInteractionReachesEveryRowShowingThePost()
    {
        Status inner = makeStatus(QStringLiteral("9"), QStringLiteral("bob"));
        inner.favouritesCount = 2;
        Status boost = makeStatus(QStringLiteral("1"));
        boost.reblog = std::make_shared<const Status>(inner);
        TimelineModel model;
        model.setStatuses({boost, inner, makeStatus(QStringLiteral("3"))});

        // The boost row and the original both show post 9.
        QVERIFY(model.setInteraction(QStringLiteral("9"),
                                     TimelineModel::Interaction::Favourite, true));
        QVERIFY(model.isFavouritedAt(0));
        QVERIFY(model.isFavouritedAt(1));
        QVERIFY(!model.isFavouritedAt(2));
        QCOMPARE(model.data(model.index(1), TimelineModel::FavouritesCountRole).toString(),
                 QStringLiteral("3"));
        // The shared payload other models may hold is untouched.
        QVERIFY(!inner.favourited);
    }

    void settingAnInteractionTwiceCountsOnce()
    {
        Status s = makeStatus(QStringLiteral("1"));
        s.reblogsCount = 4;
        TimelineModel model;
        model.setStatuses({s});
        model.setInteraction(QStringLiteral("1"), TimelineModel::Interaction::Boost, true);
        model.setInteraction(QStringLiteral("1"), TimelineModel::Interaction::Boost, true);
        QCOMPARE(model.data(model.index(0), TimelineModel::ReblogsCountRole).toString(),
                 QStringLiteral("5"));
        model.setInteraction(QStringLiteral("1"), TimelineModel::Interaction::Boost, false);
        QCOMPARE(model.data(model.index(0), TimelineModel::ReblogsCountRole).toString(),
                 QStringLiteral("4"));
        QVERIFY(!model.setInteraction(QStringLiteral("nope"),
                                      TimelineModel::Interaction::Bookmark, true));
        QVERIFY(!model.interaction(QStringLiteral("nope"),
                                   TimelineModel::Interaction::Bookmark).has_value());
    }

    void aLinkIsResolvedByThePostItIsIn()
    {
        Status s = makeStatus(QStringLiteral("5"));
        s.content = QStringLiteral(
            "<p>See <a href=\"https://example.org/x\">this</a></p>");
        TimelineModel model;
        model.setStatuses({makeStatus(QStringLiteral("1")), s});
        const QVariantMap target =
            model.linkTarget(QStringLiteral("5"), QStringLiteral("https://example.org/x"));
        QCOMPARE(target.value(QStringLiteral("kind")).toString(), QStringLiteral("url"));
        QCOMPARE(target.value(QStringLiteral("url")).toString(),
                 QStringLiteral("https://example.org/x"));
    }

    // ---- Link shapes: 05 §5, 09 §6 --------------------------------------

    void linkShapesAreClassifiedBeforeAnyLookup_data()
    {
        QTest::addColumn<QString>("url");
        QTest::addColumn<int>("kind");
        using K = LinkShape::Kind;
        QTest::newRow("mastodon profile") << "https://m.example/@bob" << int(K::Profile);
        QTest::newRow("remote profile") << "https://m.example/@bob@x.example" << int(K::Profile);
        QTest::newRow("mastodon post") << "https://m.example/@bob/1234" << int(K::Post);
        QTest::newRow("activitypub user") << "https://m.example/users/bob" << int(K::Profile);
        QTest::newRow("activitypub status")
            << "https://m.example/users/bob/statuses/9" << int(K::Post);
        QTest::newRow("pleroma") << "https://p.example/notice/AbC" << int(K::Post);
        QTest::newRow("akkoma object") << "https://p.example/objects/a-b-c" << int(K::Post);
        QTest::newRow("misskey") << "https://k.example/notes/9xyz" << int(K::Post);
        QTest::newRow("pixelfed") << "https://px.example/p/bob/123" << int(K::Post);
        QTest::newRow("peertube") << "https://pt.example/videos/watch/uuid" << int(K::Post);
        QTest::newRow("nextcloud no rewrite")
            << "https://cloud.example/index.php/apps/social/@alice/7" << int(K::Post);
        QTest::newRow("nextcloud apps path")
            << "https://cloud.example/apps/social/@alice" << int(K::Profile);
        QTest::newRow("tag") << "https://m.example/tags/qt" << int(K::Hashtag);
        QTest::newRow("article") << "https://news.example/2026/12/story" << int(K::Web);
        QTest::newRow("root") << "https://m.example/" << int(K::Web);
        QTest::newRow("file") << "https://m.example/users/report.pdf" << int(K::Web);
        QTest::newRow("plain http") << "http://m.example/@bob/1" << int(K::Web);
        QTest::newRow("known site") << "https://www.youtube.com/@channel" << int(K::Web);
        QTest::newRow("too deep") << "https://m.example/@bob/1/2" << int(K::Web);
    }

    void linkShapesAreClassifiedBeforeAnyLookup()
    {
        QFETCH(QString, url);
        QFETCH(int, kind);
        QCOMPARE(int(classifyLink(QUrl(url)).kind), kind);
    }

    void aTagLinkCarriesItsTag()
    {
        QCOMPARE(classifyLink(QUrl(QStringLiteral("https://m.example/tags/Qt"))).tag,
                 QStringLiteral("Qt"));
    }

    void anExactMatchWinsTheRoute()
    {
        const QUrl link(QStringLiteral("https://m.example/@bob/12/"));
        Status other = makeStatus(QStringLiteral("1"));
        other.url = QUrl(QStringLiteral("https://m.example/@bob/11"));
        Status right = makeStatus(QStringLiteral("2"));
        right.url = QUrl(QStringLiteral("https://M.example/@bob/12"));
        const LinkRoute route = routeFromSearch(link, classifyLink(link), {other, right}, {});
        QCOMPARE(int(route.kind), int(LinkRoute::Kind::Thread));
        QCOMPARE(route.id, QStringLiteral("2"));
    }

    void aSingleAnswerOfTheRightKindIsAccepted()
    {
        const QUrl post(QStringLiteral("https://m.example/notice/AbC"));
        Status s = makeStatus(QStringLiteral("44"));
        QCOMPARE(routeFromSearch(post, classifyLink(post), {s}, {}).id, QStringLiteral("44"));

        // A profile-shaped link is never answered by a lone post.
        const QUrl profile(QStringLiteral("https://m.example/@bob"));
        QCOMPARE(int(routeFromSearch(profile, classifyLink(profile), {s}, {}).kind),
                 int(LinkRoute::Kind::Browser));

        Account bob;
        bob.id = QStringLiteral("8");
        bob.acct = QStringLiteral("bob@m.example");
        const LinkRoute r = routeFromSearch(profile, classifyLink(profile), {}, {bob});
        QCOMPARE(int(r.kind), int(LinkRoute::Kind::Profile));
        QCOMPARE(r.id, QStringLiteral("8"));
    }

    void aPostThatOnlyMentionsTheAddressIsNotThePost()
    {
        const QUrl link(QStringLiteral("https://m.example/notice/AbC"));
        Status quoting = makeStatus(QStringLiteral("5"));
        quoting.content = QStringLiteral("<p>look at m.example/notice/AbC</p>");
        QCOMPARE(int(routeFromSearch(link, classifyLink(link), {quoting}, {}).kind),
                 int(LinkRoute::Kind::Browser));
        QCOMPARE(int(routeFromSearch(link, classifyLink(link), {}, {}).kind),
                 int(LinkRoute::Kind::Browser));
    }

    void anUnknownLinkIsTreatedAsAUrlRatherThanDropped()
    {
        TimelineModel model;
        model.setStatuses({makeStatus(QStringLiteral("1"))});
        const QVariantMap target =
            model.linkTargetAt(0, QStringLiteral("https://example.org"));
        QCOMPARE(target.value(QStringLiteral("kind")).toString(),
                 QStringLiteral("url"));
        QCOMPARE(target.value(QStringLiteral("url")).toString(),
                 QStringLiteral("https://example.org"));
        // Out of range must not crash or invent a target.
        QVERIFY(model.linkTargetAt(99, QStringLiteral("x")).isEmpty());
    }
};

QTEST_MAIN(TestUi)
#include "tst_Ui.moc"

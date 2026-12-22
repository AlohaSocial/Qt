// SPDX-License-Identifier: GPL-3.0-or-later
// 12 §2 — timeline merge: gap insertion, gap closing, no-duplicate insertion,
// position stability, deletion propagation. Plus the destructive migration
// path, which is the safety net for everything else.

#include <QTest>
#include <QSignalSpy>
#include <QSqlError>
#include <QSqlQuery>
#include <QTemporaryDir>

#include "aloha/store/AccountRepository.h"
#include "aloha/store/Database.h"
#include "aloha/store/DraftRepository.h"
#include "aloha/store/Maintenance.h"
#include "aloha/store/TimelineRepository.h"

using namespace aloha::store;
using namespace aloha::models;

namespace {

const QString kAccount  = QStringLiteral("acct-uuid");
const QString kTimeline = QStringLiteral("home");

/// Ids ascend with recency, as both Mastodon snowflakes and Nextcloud nids do.
Status makeStatus(int id, const QString& body = {})
{
    Status s;
    s.id  = QString::number(1000 + id);
    s.uri = QStringLiteral("https://e.example/s/%1").arg(id);
    s.createdAt = QDateTime::currentDateTimeUtc().addSecs(-id * 60);
    s.content = body.isEmpty()
                    ? QStringLiteral("<p>Status %1</p>").arg(id)
                    : body;
    s.visibilityRaw = QStringLiteral("public");
    s.account.id = QStringLiteral("1");
    s.account.username = QStringLiteral("alice");
    s.account.acct = QStringLiteral("alice");
    return s;
}

QList<Status> range(int from, int to)
{
    QList<Status> out;
    for (int i = from; i >= to; --i) {   // newest first, as a page arrives
        out.append(makeStatus(i));
    }
    return out;
}

}  // namespace

class TestStore : public QObject {
    Q_OBJECT

private:
    QTemporaryDir dir_;
    std::unique_ptr<Database> db_;
    std::unique_ptr<TimelineRepository> repo_;

    void seedAccount()
    {
        QSqlQuery q(db_->connection());
        q.prepare(QStringLiteral(
            "INSERT INTO account (id, instance_host, api_base, handle, added_at) "
            "VALUES (?,?,?,?,?)"));
        q.addBindValue(kAccount);
        q.addBindValue(QStringLiteral("e.example"));
        q.addBindValue(QStringLiteral("https://e.example/"));
        q.addBindValue(QStringLiteral("alice@e.example"));
        q.addBindValue(QDateTime::currentSecsSinceEpoch());
        QVERIFY(q.exec());
    }

private slots:
    void init()
    {
        db_ = std::make_unique<Database>(
            dir_.filePath(QStringLiteral("t-%1.sqlite")
                              .arg(QDateTime::currentMSecsSinceEpoch())));
        QString error;
        QVERIFY2(db_->open(&error), qPrintable(error));
        repo_ = std::make_unique<TimelineRepository>(*db_);
        seedAccount();
    }

    void cleanup()
    {
        repo_.reset();
        db_.reset();
    }

    // ---- Schema ----------------------------------------------------------

    void schemaIsCreatedAndVersioned()
    {
        QCOMPARE(db_->schemaVersion(), Database::kSchemaVersion);
        QVERIFY(!db_->wasRecreated());
    }

    void walIsEnabled()
    {
        QSqlQuery q(db_->connection());
        QVERIFY(q.exec(QStringLiteral("PRAGMA journal_mode")));
        QVERIFY(q.next());
        QCOMPARE(q.value(0).toString().toLower(), QStringLiteral("wal"));
    }

    void migratingTwiceIsANoOp()
    {
        QString error;
        QVERIFY2(db_->open(&error), qPrintable(error));
        QCOMPARE(db_->schemaVersion(), Database::kSchemaVersion);
        QSqlQuery q(db_->connection());
        q.exec(QStringLiteral("SELECT COUNT(*) FROM schema_meta"));
        QVERIFY(q.next());
        QCOMPARE(q.value(0).toInt(), 1);
    }

    // ---- Merge and ordering ---------------------------------------------

    void aColdLoadStoresEveryRowNewestFirst()
    {
        const auto result = repo_->merge(kAccount, kTimeline, range(10, 1), true, false);
        QCOMPARE(result.inserted, 10);
        QVERIFY(!result.gapInserted);

        const auto rows = repo_->rows(kAccount, kTimeline);
        QCOMPARE(rows.size(), 10);
        // Newest first, and positions strictly descending.
        QCOMPARE(rows.first().statusId, makeStatus(10).id);
        QCOMPARE(rows.last().statusId, makeStatus(1).id);
        for (int i = 1; i < rows.size(); ++i) {
            QVERIFY(rows[i - 1].position > rows[i].position);
        }
    }

    void reMergingTheSamePageInsertsNoDuplicates()
    {
        repo_->merge(kAccount, kTimeline, range(10, 1), true, false);
        const auto second = repo_->merge(kAccount, kTimeline, range(10, 1), true, false);
        QCOMPARE(second.inserted, 0);
        QCOMPARE(repo_->count(kAccount, kTimeline), 10);
    }

    void newerRowsSortAboveTheExistingCache()
    {
        repo_->merge(kAccount, kTimeline, range(5, 1), true, false);
        repo_->merge(kAccount, kTimeline, range(8, 6), true, false);

        const auto rows = repo_->rows(kAccount, kTimeline);
        QCOMPARE(rows.size(), 8);
        QCOMPARE(rows.first().statusId, makeStatus(8).id);
        QCOMPARE(rows.at(2).statusId, makeStatus(6).id);
        QCOMPARE(rows.at(3).statusId, makeStatus(5).id);
    }

    void anchorsReportTheNewestAndOldestCachedIds()
    {
        repo_->merge(kAccount, kTimeline, range(9, 3), true, false);
        QCOMPARE(repo_->newestId(kAccount, kTimeline), makeStatus(9).id);
        QCOMPARE(repo_->oldestId(kAccount, kTimeline), makeStatus(3).id);
    }

    void pagingBackwardsAppendsBelow()
    {
        repo_->merge(kAccount, kTimeline, range(10, 6), true, false);
        repo_->merge(kAccount, kTimeline, range(5, 1), false, false);

        const auto rows = repo_->rows(kAccount, kTimeline);
        QCOMPARE(rows.size(), 10);
        QCOMPARE(rows.first().statusId, makeStatus(10).id);
        QCOMPARE(rows.last().statusId, makeStatus(1).id);
        QVERIFY(!repo_->hasGap(kAccount, kTimeline));
    }

    // ---- The gap rule: 04 §3, 08 §8 rule 2 -------------------------------

    void aFullPageDisjointFromTheCacheInsertsAGap()
    {
        // Cached 1..5, then a refresh returns a *full* page of 20..16 —
        // everything between 15 and 6 is missing and the client cannot know
        // how much. Joining them silently would produce invisible holes.
        repo_->merge(kAccount, kTimeline, range(5, 1), true, false);
        const auto result =
            repo_->merge(kAccount, kTimeline, range(20, 16), true, /*pageWasFull=*/true);

        QVERIFY2(result.gapInserted, "a disjoint full page must insert a gap marker");
        QVERIFY(repo_->hasGap(kAccount, kTimeline));

        const auto rows = repo_->rows(kAccount, kTimeline);
        // The marker sits between the new page and the old cache.
        int gapIndex = -1;
        for (int i = 0; i < rows.size(); ++i) {
            if (rows[i].isGapMarker) {
                gapIndex = i;
            }
        }
        QVERIFY(gapIndex > 0);
        QCOMPARE(rows.at(gapIndex - 1).statusId, makeStatus(16).id);
        QCOMPARE(rows.at(gapIndex + 1).statusId, makeStatus(5).id);
    }

    void aPartialPageNeverInsertsAGap()
    {
        // A page shorter than the limit is the last one — there is nothing
        // beyond it to be missing.
        repo_->merge(kAccount, kTimeline, range(5, 1), true, false);
        const auto result =
            repo_->merge(kAccount, kTimeline, range(20, 16), true, /*pageWasFull=*/false);
        QVERIFY(!result.gapInserted);
        QVERIFY(!repo_->hasGap(kAccount, kTimeline));
    }

    void anOverlappingPageNeverInsertsAGap()
    {
        // The page reaches back into what is already cached, so the ranges
        // are contiguous and joining them is correct.
        repo_->merge(kAccount, kTimeline, range(10, 1), true, false);
        const auto result =
            repo_->merge(kAccount, kTimeline, range(14, 8), true, /*pageWasFull=*/true);
        QVERIFY(!result.gapInserted);
        QVERIFY(!repo_->hasGap(kAccount, kTimeline));
    }

    void aColdCacheNeverInsertsAGap()
    {
        const auto result =
            repo_->merge(kAccount, kTimeline, range(20, 1), true, /*pageWasFull=*/true);
        QVERIFY(!result.gapInserted);
    }

    void closingAGapRemovesTheMarker()
    {
        repo_->merge(kAccount, kTimeline, range(5, 1), true, false);
        repo_->merge(kAccount, kTimeline, range(20, 16), true, true);
        QVERIFY(repo_->hasGap(kAccount, kTimeline));

        // Paging inward fills the hole; the marker is then cleared by id.
        repo_->merge(kAccount, kTimeline, range(15, 6), false, false);
        const QString marker = QStringLiteral("gap:%1").arg(makeStatus(16).id);
        QVERIFY(repo_->clearGap(kAccount, kTimeline, marker));
        QVERIFY(!repo_->hasGap(kAccount, kTimeline));
        QCOMPARE(repo_->count(kAccount, kTimeline), 20);
    }

    // ---- Batch 3: anchored heads, gap rows, filling, markers --------------

    void anAnchoredHeadIsContiguousByConstruction()
    {
        // min_id = the newest cached post: the page sits right on top of the
        // cache, so a full one is not a gap.
        repo_->merge(kAccount, kTimeline, range(5, 1), true, false);
        const auto result =
            repo_->merge(kAccount, kTimeline, range(20, 6), true, true, /*anchored=*/true);
        QVERIFY(!result.gapInserted);
        QVERIFY(!repo_->hasGap(kAccount, kTimeline));
    }

    void insertedIdsAreTheNewOnesNewestFirst()
    {
        repo_->merge(kAccount, kTimeline, range(5, 1), true, false);
        const auto result = repo_->merge(kAccount, kTimeline, range(8, 4), true, false);
        QCOMPARE(result.insertedIds,
                 (QStringList{makeStatus(8).id, makeStatus(7).id, makeStatus(6).id}));
    }

    void idsOfDifferentLengthsStillMakeAGap()
    {
        // "100" sorts before "99" as text; the overlap rule does not care.
        const auto page = [](int from, int to) {
            QList<Status> out;
            for (int i = from; i >= to; --i) {
                Status s = makeStatus(i);
                s.id = QString::number(i);
                out.append(s);
            }
            return out;
        };
        repo_->merge(kAccount, kTimeline, page(99, 90), true, false);
        const auto result = repo_->merge(kAccount, kTimeline, page(140, 101), true, true);
        QVERIFY(result.gapInserted);
    }

    void entriesDrawTheGapBetweenThePosts()
    {
        repo_->merge(kAccount, kTimeline, range(5, 1), true, false);
        repo_->merge(kAccount, kTimeline, range(20, 16), true, true);
        const auto entries = repo_->entries(kAccount, kTimeline);
        QCOMPARE(entries.size(), 11);
        QVERIFY(entries.at(5).isGap());
        QCOMPARE(entries.at(4).status.id, makeStatus(16).id);
        QCOMPARE(entries.at(6).status.id, makeStatus(5).id);

        const auto bounds = repo_->gapBounds(kAccount, kTimeline, entries.at(5).gapId);
        QVERIFY(bounds.has_value());
        QCOMPARE(bounds->above, makeStatus(16).id);
        QCOMPARE(bounds->below, makeStatus(5).id);
    }

    void aShortFillClosesTheGap()
    {
        repo_->merge(kAccount, kTimeline, range(5, 1), true, false);
        repo_->merge(kAccount, kTimeline, range(20, 16), true, true);
        const QString gap = repo_->entries(kAccount, kTimeline).at(5).gapId;
        const auto fill = repo_->fillGap(kAccount, kTimeline, gap, range(15, 6), false);
        QCOMPARE(fill.inserted, 10);
        QVERIFY(fill.closed);
        QVERIFY(!repo_->hasGap(kAccount, kTimeline));
        const auto rows = repo_->rows(kAccount, kTimeline);
        QCOMPARE(rows.size(), 20);
        for (int i = 0; i < rows.size(); ++i) {
            QCOMPARE(rows.at(i).statusId, makeStatus(20 - i).id);
        }
    }

    void aFullFillMovesTheGapBelowIt()
    {
        repo_->merge(kAccount, kTimeline, range(5, 1), true, false);
        repo_->merge(kAccount, kTimeline, range(30, 26), true, true);
        const QString gap = repo_->entries(kAccount, kTimeline).at(5).gapId;
        const auto fill = repo_->fillGap(kAccount, kTimeline, gap, range(25, 16), true);
        QVERIFY(!fill.closed);
        const auto entries = repo_->entries(kAccount, kTimeline);
        // 30…16, the gap, 5…1.
        QCOMPARE(entries.size(), 21);
        QVERIFY(entries.at(15).isGap());
        QCOMPARE(entries.at(14).status.id, makeStatus(16).id);
        QCOMPARE(entries.at(16).status.id, makeStatus(5).id);
        // The rest of it reaches the cache below, which closes it even though
        // the page was full.
        const QString moved = entries.at(15).gapId;
        const auto bounds = repo_->gapBounds(kAccount, kTimeline, moved);
        QCOMPARE(bounds->above, makeStatus(16).id);
        const auto last = repo_->fillGap(kAccount, kTimeline, moved, range(15, 4), true);
        QVERIFY(last.closed);
        QCOMPARE(last.inserted, 10);
        QCOMPARE(repo_->count(kAccount, kTimeline), 30);
        QVERIFY(!repo_->hasGap(kAccount, kTimeline));
    }

    // ---- Streamed posts and pages that meet them -------------------------

    QStringList ids(const QString& key = kTimeline)
    {
        QStringList out;
        for (const TimelineRow& row : repo_->rows(kAccount, key, 1000)) {
            out.append(row.isGapMarker ? QStringLiteral("gap")
                                       : QString::number(row.statusId.toInt() - 1000));
        }
        return out;
    }

    void aStreamedPostAfterAReconnectLeavesAGapUnderIt()
    {
        repo_->merge(kAccount, kTimeline, range(5, 1), true, false);
        // The connection was down: posts may be missing below this one.
        QVERIFY(repo_->mergeStreamed(kAccount, kTimeline, makeStatus(9), false).gapInserted);
        QCOMPARE(ids(), (QStringList{"9", "gap", "5", "4", "3", "2", "1"}));
        // The next one follows on it.
        QVERIFY(!repo_->mergeStreamed(kAccount, kTimeline, makeStatus(10), true).gapInserted);
        QCOMPARE(ids().mid(0, 3), (QStringList{"10", "9", "gap"}));
    }

    void thePageAfterAReconnectGoesUnderTheStreamedPost()
    {
        // The page was asked for before 9 arrived and is written after it.
        // It used to land above 9, and the hole between 8 and 5 was joined.
        repo_->merge(kAccount, kTimeline, range(3, 1), true, false);
        repo_->mergeStreamed(kAccount, kTimeline, makeStatus(9), false);
        const auto page = repo_->merge(kAccount, kTimeline, range(9, 6), true, true);
        QVERIFY(page.gapInserted);
        QCOMPARE(ids(), (QStringList{"9", "8", "7", "6", "gap", "3", "2", "1"}));
        // The same without a hole: the page reaches the cache.
        repo_->merge(kAccount, kTimeline, range(9, 3), true, true);
        QCOMPARE(ids(), (QStringList{"9", "8", "7", "6", "5", "4", "3", "2", "1"}));
    }

    void anOlderPageThanTheTopIsPlacedByItsIds()
    {
        repo_->merge(kAccount, kTimeline, range(5, 1), true, false);
        repo_->mergeStreamed(kAccount, kTimeline, makeStatus(9), true);
        repo_->merge(kAccount, kTimeline, range(8, 4), true, true);
        QCOMPARE(ids(), (QStringList{"9", "8", "7", "6", "5", "4", "3", "2", "1"}));
    }

    void aPageOverOneOfTwoGapsKeepsTheOther()
    {
        repo_->merge(kAccount, kTimeline, range(3, 1), true, false);
        repo_->merge(kAccount, kTimeline, range(12, 10), true, true);
        repo_->merge(kAccount, kTimeline, range(22, 20), true, true);
        QCOMPARE(ids(), (QStringList{"22", "21", "20", "gap", "12", "11", "10", "gap",
                                     "3", "2", "1"}));
        // It meets 12…10 and ends below them, so what lies between it and 3
        // is as unknown as before.
        const auto page = repo_->merge(kAccount, kTimeline, range(22, 8), true, true);
        QVERIFY(page.gapInserted);
        QVERIFY(ids().endsWith("1"));
        QCOMPARE(ids().count(QStringLiteral("gap")), 1);
        QCOMPARE(ids().indexOf(QStringLiteral("gap")), 15);
    }

    void aPostMissingFromItsPlaceInAFreshPageLeaves()
    {
        repo_->merge(kAccount, kTimeline, range(10, 1), true, false);
        QList<Status> page = range(10, 5);
        page.removeAt(3);   // 7 was deleted while this computer was off
        const auto result = repo_->merge(kAccount, kTimeline, page, true, true);
        QCOMPARE(result.removedIds, QStringList{makeStatus(7).id});
        QCOMPARE(ids(), (QStringList{"10", "9", "8", "6", "5", "4", "3", "2", "1"}));
    }

    void aLatePostGoesBetweenItsNeighboursWithoutAGap()
    {
        QList<Status> page = range(10, 1);
        page.removeAt(4);   // 6
        repo_->merge(kAccount, kTimeline, page, true, false);
        QVERIFY(!repo_->mergeStreamed(kAccount, kTimeline, makeStatus(6), false).gapInserted);
        QCOMPARE(ids().indexOf(QStringLiteral("6")), 4);
        QVERIFY(!repo_->hasGap(kAccount, kTimeline));
    }

    void manyLatePostsNeverRunOutOfRoom()
    {
        // The gaps between positions are halved with every one of these.
        repo_->merge(kAccount, kTimeline, {makeStatus(100), makeStatus(1)}, true, false);
        for (int i = 2; i < 40; ++i) {
            repo_->mergeStreamed(kAccount, kTimeline, makeStatus(i), true);
        }
        QStringList expected{QStringLiteral("100")};
        for (int i = 39; i >= 1; --i) {
            expected.append(QString::number(i));
        }
        QCOMPARE(ids(), expected);
    }

    void aRankedListIsReplacedByItsFirstPage()
    {
        const QString key = QStringLiteral("interests");
        repo_->merge(kAccount, key, {makeStatus(3), makeStatus(9), makeStatus(1)}, true, true);
        QCOMPARE(ids(key), (QStringList{"3", "9", "1"}));
        repo_->merge(kAccount, key, {makeStatus(7), makeStatus(3)}, false, true);
        QCOMPARE(ids(key), (QStringList{"3", "9", "1", "7"}));
        repo_->merge(kAccount, key, {makeStatus(1), makeStatus(8)}, true, true);
        QCOMPARE(ids(key), (QStringList{"1", "8"}));
    }

    void twoGapsWithNothingBetweenThemAreDrawnOnce()
    {
        repo_->merge(kAccount, kTimeline, range(3, 1), true, false);
        repo_->merge(kAccount, kTimeline, range(12, 11), true, true);
        repo_->merge(kAccount, kTimeline, range(22, 21), true, true);
        repo_->removeStatus(kAccount, makeStatus(12).id);
        repo_->removeStatus(kAccount, makeStatus(11).id);
        const auto entries = repo_->entries(kAccount, kTimeline);
        QCOMPARE(std::count_if(entries.begin(), entries.end(),
                               [](const TimelineEntry& e) { return e.isGap(); }), 1);
    }

    void markersAreKeptPerAccountAndTimeline()
    {
        QVERIFY(repo_->marker(kAccount, QStringLiteral("home")).isEmpty());
        repo_->setMarker(kAccount, QStringLiteral("home"), QStringLiteral("42"));
        repo_->setMarker(kAccount, QStringLiteral("notifications"), QStringLiteral("7"));
        repo_->setMarker(kAccount, QStringLiteral("home"), QStringLiteral("43"));
        QCOMPARE(repo_->marker(kAccount, QStringLiteral("home")), QStringLiteral("43"));
        QCOMPARE(repo_->marker(kAccount, QStringLiteral("notifications")), QStringLiteral("7"));
    }

    // ---- Statuses --------------------------------------------------------

    void statusRoundTripsThroughTheStore()
    {
        Status s = makeStatus(1, QStringLiteral(
            "<p>hello <strong>world</strong> &amp; friends</p>"));
        s.favourited = true;
        s.favouritesCount = 7;
        s.spoilerText = QStringLiteral("cw");
        s.sensitive = true;
        repo_->merge(kAccount, kTimeline, {s}, true, false);

        const auto back = repo_->status(kAccount, s.id);
        QVERIFY(back.has_value());
        QCOMPARE(back->content, s.content);
        QCOMPARE(back->favourited, true);
        QCOMPARE(back->favouritesCount, 7);
        QCOMPARE(back->spoilerText, QStringLiteral("cw"));
        QVERIFY(back->sensitive);
        QCOMPARE(back->account.username, QStringLiteral("alice"));
    }

    void plainTextIsDerivedAtWriteTime()
    {
        // 04 §1 — deriving it anywhere else would mean two parsers that can
        // disagree.
        Status s = makeStatus(1, QStringLiteral(
            "<p>hello <strong>world</strong> &amp; friends</p>"));
        repo_->merge(kAccount, kTimeline, {s}, true, false);

        QSqlQuery q(db_->connection());
        q.prepare(QStringLiteral(
            "SELECT plain_text FROM status WHERE account_id = ? AND server_id = ?"));
        q.addBindValue(kAccount);
        q.addBindValue(s.id);
        QVERIFY(q.exec());
        QVERIFY(q.next());
        QCOMPARE(q.value(0).toString(), QStringLiteral("hello world & friends"));
    }

    void aBoostStoresItsTargetAsAStatusInItsOwnRight()
    {
        Status inner = makeStatus(2, QStringLiteral("<p>original</p>"));
        Status boost = makeStatus(3);
        boost.reblog = std::make_shared<const Status>(inner);
        repo_->merge(kAccount, kTimeline, {boost}, true, false);

        QVERIFY(repo_->status(kAccount, boost.id).has_value());
        QVERIFY2(repo_->status(kAccount, inner.id).has_value(),
                 "a status appears in several timelines and must be stored once");
    }

    void everythingWrittenIsReadBack()
    {
        // A field written and never read is a field the cache drops: Home
        // paints from the cache after every refresh, so a poll, a card, a
        // mention or a boost lost here is lost on screen.
        Status inner = makeStatus(2, QStringLiteral("<p>original @bob</p>"));
        inner.account.id = QStringLiteral("9");
        inner.editedAt = QDateTime::currentDateTimeUtc().addSecs(-30);
        inner.language = QStringLiteral("de");
        inner.pinned = true;
        inner.muted = true;
        inner.inReplyToId = QStringLiteral("1001");
        inner.inReplyToAccountId = QStringLiteral("7");
        inner.quoteOfId = QStringLiteral("1000");
        Mention m;
        m.id = QStringLiteral("7");
        m.acct = QStringLiteral("bob@b.example");
        m.username = QStringLiteral("bob");
        inner.mentions = {m};
        inner.social = QJsonObject{{QStringLiteral("place"),
            QJsonObject{{QStringLiteral("id"), QStringLiteral("12")}, {QStringLiteral("name"), QStringLiteral("Lisbon")}}}};
        CustomEmoji e;
        e.shortcode = QStringLiteral("blobcat");
        e.url = QUrl(QStringLiteral("https://e.example/blobcat.png"));
        e.staticUrl = e.url;
        inner.emojis = {e};
        Card card;
        card.url = QUrl(QStringLiteral("https://news.example/a"));
        card.title = QStringLiteral("A headline");
        inner.card = card;
        Poll poll;
        poll.id = QStringLiteral("p1");
        poll.options = {PollOption{QStringLiteral("Yes"), 3},
                        PollOption{QStringLiteral("No"), 1}};
        poll.votesCount = 4;
        inner.poll = poll;

        Status boost = makeStatus(3);
        boost.content.clear();
        boost.reblog = std::make_shared<const Status>(inner);
        repo_->merge(kAccount, kTimeline, {boost}, true, false);

        const QList<Status> back = repo_->statuses(kAccount, kTimeline);
        QCOMPARE(back.size(), 1);
        QVERIFY2(back.front().isBoost(), "a boost is painted as the post it boosts");
        const Status& shown = back.front().displayed();
        QCOMPARE(shown.id, inner.id);
        QCOMPARE(shown.account.id, QStringLiteral("9"));
        QVERIFY(shown.editedAt.has_value());
        QCOMPARE(shown.language, QStringLiteral("de"));
        QVERIFY(shown.pinned);
        QVERIFY(shown.muted);
        QCOMPARE(shown.inReplyToId.value_or(QString()), QStringLiteral("1001"));
        QCOMPARE(shown.inReplyToAccountId.value_or(QString()), QStringLiteral("7"));
        QCOMPARE(shown.quoteOfId.value_or(QString()), QStringLiteral("1000"));
        QCOMPARE(shown.mentions.size(), 1);
        QCOMPARE(shown.mentions.front().acct, QStringLiteral("bob@b.example"));
        QCOMPARE(shown.emojis.size(), 1);
        QVERIFY(shown.card.has_value());
        QCOMPARE(shown.card->title, QStringLiteral("A headline"));
        QVERIFY(shown.poll.has_value());
        QCOMPARE(shown.poll->options.size(), 2);
        QCOMPARE(shown.poll->options.at(0).votesCount.value_or(-1), 3);
        QCOMPARE(shown.social, inner.social);
    }

    void whatAPostDrawsSurvivesTheCache()
    {
        Status quoted = makeStatus(1, QStringLiteral("<p>the quoted words</p>"));
        Status s = makeStatus(2);
        s.quote = std::make_shared<const Status>(quoted);
        s.quoteOfId = quoted.id;
        s.quoteState = QStringLiteral("accepted");
        s.reactions = {Reaction{QStringLiteral("🎉"), 3, true, std::nullopt}};
        StatusEvent event;
        event.name = QStringLiteral("Picnic");
        event.start = QDateTime(QDate(2027, 5, 1), QTime(12, 0), QTimeZone::UTC);
        event.location = QStringLiteral("The park");
        s.event = event;
        s.application = StatusApplication{QStringLiteral("Aloha Social"),
                                          QUrl(QStringLiteral("https://aloha.social"))};
        s.dislikesCount = 4;
        Poll poll;
        poll.id = QStringLiteral("p");
        poll.options = {PollOption{QStringLiteral("Yes"), 1}};
        poll.votersCount = 1;
        poll.ownVotes = {0};
        s.poll = poll;
        repo_->merge(kAccount, kTimeline, {s}, true, false);

        Status back = repo_->statuses(kAccount, kTimeline).first();
        QCOMPARE(back.reactions.size(), 1);
        QCOMPARE(back.reactions.first().count, 3);
        QVERIFY(back.reactions.first().me);
        QVERIFY(back.event.has_value());
        QCOMPARE(back.event->name, QStringLiteral("Picnic"));
        QCOMPARE(back.event->start, event.start);
        QVERIFY(back.application.has_value());
        QCOMPARE(back.application->name, QStringLiteral("Aloha Social"));
        QCOMPARE(back.quoteState, QStringLiteral("accepted"));
        QVERIFY2(back.quote, "the quoted post is drawn from the cache too");
        QCOMPARE(back.quote->content, quoted.content);
        QCOMPARE(back.dislikesCount.value_or(0), 4);
        QCOMPARE(back.poll->votersCount.value_or(0), 1);
        QCOMPARE(back.poll->ownVotes, QList<int>{0});

        // A list leaves out the app; the opened post had said it.
        Status again = s;
        again.application.reset();
        again.reactions.clear();
        again.quoteState = QStringLiteral("revoked");
        again.quote.reset();
        repo_->merge(kAccount, kTimeline, {again}, true, false);
        back = repo_->statuses(kAccount, kTimeline).first();
        QVERIFY(back.application.has_value());
        QVERIFY(back.reactions.isEmpty());
        QVERIFY2(!back.quote, "a revoked quote is not drawn from an older copy");
    }

    void aFresherCopyReplacesEverything()
    {
        // The author renamed themself, and the edit changed the audience,
        // the hashtags and the mentions.
        Status s = makeStatus(1);
        repo_->merge(kAccount, kTimeline, {s}, true, false);
        s.account.displayName = QStringLiteral("Alice, renamed");
        s.visibilityRaw = QStringLiteral("unlisted");
        s.language = QStringLiteral("de");
        Tag tag;
        tag.name = QStringLiteral("spring");
        s.tags = {tag};
        Mention m;
        m.id = QStringLiteral("7");
        m.acct = QStringLiteral("bob@b.example");
        s.mentions = {m};
        QVERIFY(repo_->updateStatus(kAccount, s));
        const auto back = repo_->status(kAccount, s.id);
        QCOMPARE(back->account.displayName, QStringLiteral("Alice, renamed"));
        QCOMPARE(back->visibilityRaw, QStringLiteral("unlisted"));
        QCOMPARE(back->language, QStringLiteral("de"));
        QCOMPARE(back->tags.size(), 1);
        QCOMPARE(back->mentions.size(), 1);
    }

    void blockingRemovesTheAuthorsPostsAndTheirBoosts()
    {
        Status mine = makeStatus(1);
        Status theirs = makeStatus(2);
        theirs.account.id = QStringLiteral("66");
        Status boostOfTheirs = makeStatus(3);   // by alice, boosting theirs
        boostOfTheirs.reblog = std::make_shared<const Status>(theirs);
        Status alsoTheirs = makeStatus(4);
        alsoTheirs.account.id = QStringLiteral("66");
        repo_->merge(kAccount, kTimeline, {alsoTheirs, boostOfTheirs, theirs, mine},
                     true, false);
        QCOMPARE(repo_->count(kAccount, kTimeline), 4);

        QVERIFY(repo_->removeStatusesByAuthor(kAccount, QStringLiteral("66")) >= 3);
        const QList<Status> left = repo_->statuses(kAccount, kTimeline);
        QCOMPARE(left.size(), 1);
        QCOMPARE(left.front().id, mine.id);
    }

    // ---- 04 §4: what the cache keeps --------------------------------------

    MaintenanceReport maintainInBackground(const CachePolicy& policy = {})
    {
        MaintenanceReport report;
        const std::atomic_bool cancelled = false;
        std::unique_ptr<QThread> worker(QThread::create(
            [&] { report = maintain(*db_, policy, cancelled); }));
        worker->start();
        worker->wait();
        return report;
    }

    void age(int days)
    {
        QSqlQuery q(db_->connection());
        q.prepare(QStringLiteral("UPDATE status SET cached_at = cached_at - ?"));
        q.addBindValue(days * 24 * 3600);
        QVERIFY(q.exec());
    }

    void theOldestEntriesOfALongListGo()
    {
        repo_->merge(kAccount, kTimeline, range(700, 1), true, false);
        repo_->merge(kAccount, QStringLiteral("public:local"), range(700, 401), true, false);
        repo_->merge(kAccount, QStringLiteral("mode:photos:home"), range(700, 401), true, false);
        CachePolicy policy;
        policy.shown.insert(CachePolicy::shownKey(kAccount, QStringLiteral("mode:photos:home")), 250);
        const auto report = maintainInBackground(policy);
        QVERIFY(report.healthy);
        QCOMPARE(report.entriesRemoved, 200 + 100 + 50);
        QCOMPARE(repo_->count(kAccount, kTimeline), 500);
        QCOMPARE(repo_->newestId(kAccount, kTimeline), makeStatus(700).id);
        QCOMPARE(repo_->oldestId(kAccount, kTimeline), makeStatus(201).id);
        QCOMPARE(repo_->count(kAccount, QStringLiteral("public:local")), 200);
        QCOMPARE(repo_->count(kAccount, QStringLiteral("mode:photos:home")), 250);
        // Posts nothing shows stay a week: 700…201 are in a list, 200…1 not.
        QCOMPARE(report.statusesRemoved, 0);
        age(8);
        QCOMPARE(maintainInBackground(policy).statusesRemoved, 200);
        QVERIFY(repo_->status(kAccount, makeStatus(201).id).has_value());
        QVERIFY(!repo_->status(kAccount, makeStatus(200).id).has_value());
    }

    void whatIsStillWantedIsNotSwept()
    {
        QSqlQuery q(db_->connection());
        QVERIFY(q.exec(QStringLiteral("UPDATE account SET server_account_id = '42'")));
        Status bookmarked = makeStatus(1);
        bookmarked.bookmarked = true;
        Status own = makeStatus(2);
        own.account.id = QStringLiteral("42");
        const Status answered = makeStatus(3);
        const Status quotedInDraft = makeStatus(4);
        const Status forgotten = makeStatus(5);
        for (const Status& s : {bookmarked, own, answered, quotedInDraft, forgotten}) {
            QVERIFY(repo_->updateStatus(kAccount, s));
        }
        Status boost = makeStatus(20);
        Status target = makeStatus(10);
        target.quote = std::make_shared<const Status>(makeStatus(9));
        target.quoteOfId = makeStatus(9).id;
        boost.reblog = std::make_shared<const Status>(target);
        repo_->merge(kAccount, kTimeline, {boost}, true, false);
        DraftRepository drafts(*db_);
        Draft draft;
        draft.id = QStringLiteral("d");
        draft.accountId = kAccount;
        draft.inReplyToId = answered.id;
        draft.extra = {{QStringLiteral("quote"), QJsonObject{{QStringLiteral("id"), quotedInDraft.id}}}};
        QVERIFY(drafts.save(draft));

        age(8);
        QCOMPARE(maintainInBackground().statusesRemoved, 1);
        QVERIFY(!repo_->status(kAccount, forgotten.id).has_value());
        for (const Status& s : {bookmarked, own, answered, quotedInDraft}) {
            QVERIFY(repo_->status(kAccount, s.id).has_value());
        }
        const Status shown = repo_->statuses(kAccount, kTimeline).first().displayed();
        QCOMPARE(shown.id, target.id);
        QVERIFY(shown.quote);
    }

    void aListNobodyOpensAnyMoreGoes()
    {
        const QString profile = QStringLiteral("account:9:0");
        repo_->merge(kAccount, kTimeline, range(3, 1), true, false);
        repo_->merge(kAccount, profile, range(13, 11), true, false);
        age(31);
        maintainInBackground();
        QCOMPARE(repo_->count(kAccount, profile), 0);
        QCOMPARE(repo_->count(kAccount, kTimeline), 3);
    }

    void contentKindIsClassifiedOnInsert()
    {
        Status s = makeStatus(1);
        MediaAttachment video;
        video.id = QStringLiteral("m1");
        video.kind = AttachmentKind::Video;
        video.kindRaw = QStringLiteral("video");
        video.original.width = 720;
        video.original.height = 1280;
        video.original.duration = 24;
        s.attachments = {video};
        repo_->merge(kAccount, kTimeline, {s}, true, false);

        QSqlQuery q(db_->connection());
        q.prepare(QStringLiteral(
            "SELECT content_kind FROM status WHERE account_id = ? AND server_id = ?"));
        q.addBindValue(kAccount);
        q.addBindValue(s.id);
        q.exec();
        QVERIFY(q.next());
        QCOMPARE(q.value(0).toString(), QStringLiteral("short"));
    }

    // ---- Deletions and interactions --------------------------------------

    void deletingAStatusRemovesEveryEntryPointingAtIt()
    {
        // 08 §8 rule 3 — in every timeline, not just the visible one.
        repo_->merge(kAccount, kTimeline, range(3, 1), true, false);
        repo_->merge(kAccount, QStringLiteral("mode:photos:home"), range(3, 1),
                     true, false);
        const QString victim = makeStatus(2).id;

        QCOMPARE(repo_->removeStatus(kAccount, victim), 2);
        QCOMPARE(repo_->count(kAccount, kTimeline), 2);
        QCOMPARE(repo_->count(kAccount, QStringLiteral("mode:photos:home")), 2);
        QVERIFY(!repo_->status(kAccount, victim).has_value());
    }

    void optimisticInteractionsWriteImmediately()
    {
        Status s = makeStatus(1);
        s.favouritesCount = 4;
        repo_->merge(kAccount, kTimeline, {s}, true, false);

        QVERIFY(repo_->setInteraction(kAccount, s.id,
                                      QStringLiteral("favourited"), true, +1));
        auto after = repo_->status(kAccount, s.id);
        QVERIFY(after->favourited);
        QCOMPARE(after->favouritesCount, 5);

        // And roll back cleanly when the server refuses.
        QVERIFY(repo_->setInteraction(kAccount, s.id,
                                      QStringLiteral("favourited"), false, -1));
        after = repo_->status(kAccount, s.id);
        QVERIFY(!after->favourited);
        QCOMPARE(after->favouritesCount, 4);
    }

    void aCounterNeverGoesNegative()
    {
        Status s = makeStatus(1);
        s.favouritesCount = 0;
        repo_->merge(kAccount, kTimeline, {s}, true, false);
        repo_->setInteraction(kAccount, s.id, QStringLiteral("favourited"), false, -1);
        QCOMPARE(repo_->status(kAccount, s.id)->favouritesCount, 0);
    }

    void anUnvettedColumnNameIsRefused()
    {
        // The column is interpolated into SQL, so it is checked against an
        // allow-list rather than trusted.
        QVERIFY(!repo_->setInteraction(kAccount, QStringLiteral("1"),
                                       QStringLiteral("1=1; DROP TABLE status--"),
                                       true, 0));
    }

    void changeSignalsFire()
    {
        QSignalSpy spy(repo_.get(), &TimelineRepository::timelineChanged);
        repo_->merge(kAccount, kTimeline, range(3, 1), true, false);
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.first().at(1).toString(), kTimeline);
    }

    // ---- The destructive path: 04 §5 -------------------------------------

    void clearingCachedContentKeepsAccountsAndDrafts()
    {
        repo_->merge(kAccount, kTimeline, range(5, 1), true, false);
        QSqlQuery draft(db_->connection());
        draft.prepare(QStringLiteral(
            "INSERT INTO draft (id, account_id, body, updated_at) VALUES (?,?,?,?)"));
        draft.addBindValue(QStringLiteral("d1"));
        draft.addBindValue(kAccount);
        draft.addBindValue(QStringLiteral("unsent"));
        draft.addBindValue(QDateTime::currentSecsSinceEpoch());
        QVERIFY(draft.exec());

        QVERIFY(db_->clearCachedContent());

        QCOMPARE(repo_->count(kAccount, kTimeline), 0);

        QSqlQuery check(db_->connection());
        check.exec(QStringLiteral("SELECT COUNT(*) FROM account"));
        QVERIFY(check.next());
        QCOMPARE(check.value(0).toInt(), 1);

        check.exec(QStringLiteral("SELECT COUNT(*) FROM draft"));
        QVERIFY(check.next());
        QCOMPARE(check.value(0).toInt(), 1);
    }

    // ---- Accounts: 03 §6 -------------------------------------------------

    void accountsAreKeyedByUuidNotHandle()
    {
        AccountRepository repo(*db_);
        const int before = repo.all().size();   // init() seeds one
        StoredAccount a;
        a.instanceHost = QStringLiteral("cloud.example");
        a.apiBase      = QUrl(QStringLiteral("https://cloud.example/"));
        a.handle       = QStringLiteral("alice@cloud.example");
        a.displayName  = QStringLiteral("Alice");
        const QString id = repo.upsert(a);
        QVERIFY(!id.isEmpty());
        QVERIFY(!QUuid::fromString(id).isNull());

        // The same identity signing in again updates rather than duplicating.
        a.displayName = QStringLiteral("Alice Renamed");
        QCOMPARE(repo.upsert(a), id);
        QCOMPARE(repo.all().size(), before + 1);
        QCOMPARE(repo.byId(id)->displayName, QStringLiteral("Alice Renamed"));
    }

    void theSameHandleOnTwoServersAreDistinctAccounts()
    {
        AccountRepository repo(*db_);
        const int before = repo.all().size();
        StoredAccount a;
        a.instanceHost = QStringLiteral("one.example");
        a.apiBase      = QUrl(QStringLiteral("https://one.example/"));
        a.handle       = QStringLiteral("alice@one.example");
        StoredAccount b = a;
        b.instanceHost = QStringLiteral("two.example");
        b.apiBase      = QUrl(QStringLiteral("https://two.example/"));
        b.handle       = QStringLiteral("alice@two.example");

        const QString idA = repo.upsert(a);
        const QString idB = repo.upsert(b);
        QVERIFY(idA != idB);
        QCOMPARE(repo.all().size(), before + 2);
    }

    void capabilitiesRoundTripWithTheAccount()
    {
        AccountRepository repo(*db_);
        StoredAccount a;
        a.instanceHost = QStringLiteral("cloud.example");
        a.apiBase      = QUrl(QStringLiteral("https://cloud.example/"));
        a.handle       = QStringLiteral("alice@cloud.example");
        a.capabilities.softwareName    = QStringLiteral("nextcloud social");
        a.capabilities.onlyVideoFilter = true;
        a.capabilities.stories         = true;
        const QString id = repo.upsert(a);

        const auto back = repo.byId(id);
        QVERIFY(back.has_value());
        QVERIFY(back->capabilities.isNextcloudSocial());
        QVERIFY(back->capabilities.onlyVideoFilter);
        QVERIFY(back->capabilities.stories);
    }

    void removingAnAccountTakesItsCachedContentWithIt()
    {
        AccountRepository repo(*db_);
        StoredAccount a;
        a.instanceHost = QStringLiteral("cloud.example");
        a.apiBase      = QUrl(QStringLiteral("https://cloud.example/"));
        a.handle       = QStringLiteral("alice@cloud.example");
        const QString id = repo.upsert(a);

        repo_->merge(id, kTimeline, range(3, 1), true, false);
        QCOMPARE(repo_->count(id, kTimeline), 3);

        QVERIFY(repo.remove(id));
        QCOMPARE(repo_->count(id, kTimeline), 0);
        QVERIFY(!repo.byId(id).has_value());
    }

    void anAccountCanBeMarkedForReauthenticationWithoutLosingItsCache()
    {
        // 03 §6 — a revoked token leaves the account in the list, marked,
        // with its cache intact.
        AccountRepository repo(*db_);
        StoredAccount a;
        a.instanceHost = QStringLiteral("cloud.example");
        a.apiBase      = QUrl(QStringLiteral("https://cloud.example/"));
        a.handle       = QStringLiteral("alice@cloud.example");
        const QString id = repo.upsert(a);
        repo_->merge(id, kTimeline, range(2, 1), true, false);

        QVERIFY(repo.setNeedsReauthentication(id, true));
        QVERIFY(repo.byId(id)->needsReauthentication);
        QCOMPARE(repo_->count(id, kTimeline), 2);
    }

    void thePublicPseudoAccountIsNotListedAsASignedInAccount()
    {
        AccountRepository repo(*db_);
        QSqlQuery q(db_->connection());
        q.prepare(QStringLiteral(
            "INSERT INTO account (id, instance_host, api_base, handle, added_at) "
            "VALUES ('local-public','','','public',0)"));
        QVERIFY(q.exec());
        // The seeded test account is real and is listed; the pseudo-account
        // used for anonymous reading is not.
        for (const StoredAccount& a : repo.all()) {
            QVERIFY2(a.handle != QStringLiteral("public"),
                     "the anonymous pseudo-account must not appear in the list");
        }
    }

    void aDatabaseOfVersion2IsUpgraded()
    {
        const QString path = dir_.filePath(QStringLiteral("v2.sqlite"));
        {
            Database db(path);
            QVERIFY(db.open());
            QSqlQuery q(db.connection());
            QVERIFY(q.exec(QStringLiteral("DROP INDEX status_by_reblog")));
            for (const char* column : {"event_json", "application_json", "quote_state",
                                       "dislikes_count"}) {
                QVERIFY(q.exec(QStringLiteral("ALTER TABLE status DROP COLUMN %1")
                                   .arg(QLatin1String(column))));
            }
            QVERIFY(q.exec(QStringLiteral("UPDATE schema_meta SET version = 2")));
        }
        Database db(path);
        QString error;
        QVERIFY2(db.open(&error), qPrintable(error));
        QVERIFY(!db.wasRecreated());
        QCOMPARE(db.schemaVersion(), Database::kSchemaVersion);
        QSqlQuery q(db.connection());
        QVERIFY(q.exec(QStringLiteral(
            "SELECT event_json, application_json, quote_state, dislikes_count FROM status")));
    }

    void aCorruptFileIsMovedAsideRatherThanAborting()
    {
        const QString path = dir_.filePath(QStringLiteral("corrupt.sqlite"));
        {
            QFile f(path);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("this is definitely not a SQLite database, not even close");
        }
        Database broken(path);
        QString error;
        // It must come up working rather than refusing to start.
        QVERIFY2(broken.open(&error), qPrintable(error));
        QCOMPARE(broken.schemaVersion(), Database::kSchemaVersion);
        QVERIFY(broken.wasRecreated());
        QCOMPARE(broken.salvagedAccounts(), 0);
        QCOMPARE(QDir(dir_.path()).entryList({QStringLiteral("corrupt.sqlite.corrupt-*")}).size(), 1);
    }

    void aDamagedDatabaseKeepsItsAccountsAndDrafts()
    {
        const QString path = dir_.filePath(QStringLiteral("damaged.sqlite"));
        {
            Database db(path);
            QVERIFY(db.open());
            AccountRepository accounts(db);
            StoredAccount alice;
            alice.id = QStringLiteral("a1");
            alice.instanceHost = QStringLiteral("e.example");
            alice.apiBase = QUrl(QStringLiteral("https://e.example/"));
            alice.handle = QStringLiteral("alice@e.example");
            QCOMPARE(accounts.upsert(alice), QStringLiteral("a1"));
            DraftRepository drafts(db);
            Draft draft;
            draft.id = QStringLiteral("d1");
            draft.accountId = QStringLiteral("a1");
            draft.body = QStringLiteral("half a thought");
            QVERIFY(drafts.save(draft));
            // What a failed quick_check, or a read that hit a damaged page,
            // leaves for the next start.
            db.markDamaged();
        }
        Database again(path);
        QVERIFY(again.open());
        QVERIFY(again.wasRecreated());
        QCOMPARE(again.salvagedAccounts(), 1);
        AccountRepository accounts(again);
        QCOMPARE(accounts.all().size(), 1);
        QCOMPARE(accounts.all().first().handle, QStringLiteral("alice@e.example"));
        DraftRepository drafts(again);
        QVERIFY(drafts.get(QStringLiteral("d1")).has_value());
        QCOMPARE(drafts.get(QStringLiteral("d1"))->body, QStringLiteral("half a thought"));
        again.close();
        // Repaired once, not on every start.
        Database third(path);
        QVERIFY(third.open());
        QVERIFY(!third.wasRecreated());
    }

    void aDatabaseFromANewerVersionIsLeftAlone()
    {
        const QString path = dir_.filePath(QStringLiteral("newer.sqlite"));
        {
            Database db(path);
            QVERIFY(db.open());
            QSqlQuery q(db.connection());
            QVERIFY(q.exec(QStringLiteral("UPDATE schema_meta SET version = 999")));
        }
        Database db(path);
        QString error;
        QVERIFY(!db.open(&error));
        QCOMPARE(db.problem(), StoreProblem::NewerVersion);
        QVERIFY(!db.wasRecreated());
        QVERIFY(QFile::exists(path));
        // The app still works for this session, in memory.
        QVERIFY(db.openInMemory());
        QVERIFY(db.isInMemory());
        QCOMPARE(db.problem(), StoreProblem::NewerVersion);
        db.close();
        QSqlDatabase raw = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), QStringLiteral("raw"));
        raw.setDatabaseName(path);
        QVERIFY(raw.open());
        {
            QSqlQuery q(raw);
            QVERIFY(q.exec(QStringLiteral("SELECT version FROM schema_meta")) && q.next());
            QCOMPARE(q.value(0).toInt(), 999);
        }
        raw.close();
        raw = {};
        QSqlDatabase::removeDatabase(QStringLiteral("raw"));
    }

    void aFileThatCannotBeOpenedIsNotCalledDamaged()
    {
        // A directory in its place is what SQLite cannot open: the same
        // answer as a missing permission or a failing disk.
        const QString path = dir_.filePath(QStringLiteral("blocked.sqlite"));
        QVERIFY(QDir().mkpath(path));
        Database db(path);
        QVERIFY(!db.open());
        QCOMPARE(db.problem(), StoreProblem::Unavailable);
        QVERIFY(!db.wasRecreated());
        QVERIFY(QFileInfo(path).isDir());
    }

    void aDamagedPageIsReportedOnceAndRepairedNextTime()
    {
        const QString path = dir_.filePath(QStringLiteral("page.sqlite"));
        Database db(path);
        QVERIFY(db.open());
        QList<StoreProblem> said;
        db.setProblemHandler([&said](StoreProblem p) { said.append(p); });
        const QSqlError corrupt(QStringLiteral("x"), QStringLiteral("malformed"),
                                QSqlError::StatementError, QStringLiteral("11"));
        db.report(QSqlError(QStringLiteral("x"), QStringLiteral("no such column"),
                            QSqlError::StatementError, QStringLiteral("1")));
        QVERIFY(said.isEmpty());
        db.report(corrupt);
        db.report(corrupt);
        QCOMPARE(said, QList<StoreProblem>{StoreProblem::Damaged});
        db.close();
        Database again(path);
        QVERIFY(again.open());
        QVERIFY(again.wasRecreated());
    }

    void theFilesAreReadableByTheirOwnerOnly()
    {
#ifdef Q_OS_WIN
        QSKIP("Windows keeps the profile private by its access lists.");
#endif
        const auto others = QFileDevice::ReadGroup | QFileDevice::WriteGroup
                          | QFileDevice::ReadOther | QFileDevice::WriteOther;
        repo_->merge(kAccount, kTimeline, range(3, 1), true, false);
        for (const char* suffix : {"", "-wal", "-shm"}) {
            const QString path = db_->filePath() + QLatin1String(suffix);
            QVERIFY2(QFile::exists(path), qPrintable(path));
            QVERIFY2(!(QFile::permissions(path) & others), qPrintable(path));
        }
    }
};

QTEST_MAIN(TestStore)
#include "tst_Store.moc"

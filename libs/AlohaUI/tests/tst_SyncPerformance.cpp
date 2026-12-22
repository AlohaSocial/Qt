// SPDX-License-Identifier: GPL-3.0-or-later
//
// What a reload of Home costs on the GUI thread, measured on a cache of
// 5,000 posts. The figures are printed rather than asserted: they depend on
// the machine. What is asserted is the shape of the work — a streamed post
// must not cost a read per row on screen.

#include "aloha/store/AccountRepository.h"
#include "aloha/store/Database.h"
#include "aloha/store/TimelineRepository.h"
#include "aloha/ui/CachedEntries.h"
#include "aloha/ui/TimelineModel.h"

#include <QElapsedTimer>
#include <QTemporaryDir>
#include <QtTest>

#include <algorithm>

using namespace aloha;

namespace {

const QString kAccount = QStringLiteral("alice@e.example");
const QString kHome = QStringLiteral("home");
constexpr int kPosts = 5000;

QString idOf(int n)
{
    return QString::number(110'000'000'000'000'000LL + n);
}

models::Status post(int n)
{
    models::Status s;
    s.id = idOf(n);
    s.uri = QStringLiteral("https://e.example/s/%1").arg(n);
    s.createdAt = QDateTime::fromSecsSinceEpoch(1'700'000'000 + n * 60, QTimeZone::UTC);
    s.content = QStringLiteral("<p>Post %1 with a <a href=\"https://e.example/tags/tag%2\">#tag%2</a>, "
                               "a few words of text, and a second sentence.</p>").arg(n).arg(n % 50);
    s.visibilityRaw = QStringLiteral("public");
    s.account.id = QString::number(1 + n % 40);
    s.account.username = QStringLiteral("person%1").arg(n % 40);
    s.account.acct = s.account.username + QStringLiteral("@e.example");
    s.account.displayName = QStringLiteral("Person %1").arg(n % 40);
    if (n % 3 == 0) {
        models::MediaAttachment a;
        a.id = QStringLiteral("m%1").arg(n);
        a.kind = models::AttachmentKind::Image;
        a.kindRaw = QStringLiteral("image");
        a.url = QUrl(QStringLiteral("https://e.example/m/%1.jpg").arg(n));
        s.attachments = {a};
    }
    if (n % 5 == 0) {
        models::Status boost;
        boost.id = s.id;
        boost.uri = s.uri + QStringLiteral("/boost");
        boost.createdAt = s.createdAt;
        boost.visibilityRaw = s.visibilityRaw;
        boost.account = s.account;
        s.id = QString::number(100'000'000'000'000'000LL + n);
        boost.reblog = std::make_shared<const models::Status>(s);
        return boost;
    }
    return s;
}

double ms(const QElapsedTimer& t) { return double(t.nsecsElapsed()) / 1e6; }

}  // namespace

class TestSyncPerformance : public QObject {
    Q_OBJECT

private:
    QTemporaryDir dir_;
    std::unique_ptr<store::Database> db_;
    std::unique_ptr<store::TimelineRepository> repo_;

private slots:
    void initTestCase()
    {
        db_ = std::make_unique<store::Database>(dir_.filePath(QStringLiteral("bench.sqlite")));
        QVERIFY(db_->open());
        store::AccountRepository accounts(*db_);
        store::StoredAccount account;
        account.id = kAccount;
        account.instanceHost = QStringLiteral("e.example");
        account.apiBase = QUrl(QStringLiteral("https://e.example/"));
        account.handle = kAccount;
        QCOMPARE(accounts.upsert(account), kAccount);
        repo_ = std::make_unique<store::TimelineRepository>(*db_);
        for (int top = kPosts; top > 0; top -= 40) {
            QList<models::Status> page;
            for (int n = top; n > top - 40 && n > 0; --n) {
                page.append(post(n));
            }
            repo_->merge(kAccount, kHome, page, /*atHead=*/false, true);
        }
        QCOMPARE(repo_->count(kAccount, kHome), kPosts);
    }

    void reloadAfterOneStreamedPost_data()
    {
        QTest::addColumn<int>("shown");
        QTest::newRow("200 shown") << 200;
        QTest::newRow("1000 shown") << 1000;
        QTest::newRow("5000 shown") << 5000;
    }

    void reloadAfterOneStreamedPost()
    {
        QFETCH(int, shown);
        static int next = kPosts;
        ui::TimelineModel model;
        QElapsedTimer t;
        t.start();
        model.setEntries(ui::cachedEntries(*repo_, kAccount, model,
                                           repo_->rows(kAccount, kHome, shown), std::nullopt));
        const double first = ms(t);

        double merged = 0;
        double read = 0;
        double diffed = 0;
        constexpr int kRounds = 5;
        for (int i = 0; i < kRounds; ++i) {
            const models::Status fresh = post(++next);
            t.restart();
            repo_->mergeStreamed(kAccount, kHome, fresh, true);
            merged += ms(t);
            t.restart();
            const auto entries = ui::cachedEntries(*repo_, kAccount, model,
                                                   repo_->rows(kAccount, kHome, shown),
                                                   ui::idsIn({fresh}));
            read += ms(t);
            // One new post is one post read, whatever the list holds.
            QCOMPARE(entries.size(), shown);
            QCOMPARE(std::ranges::count_if(entries, [](const auto& e) {
                         return e.keep.isEmpty() && e.gapId.isEmpty();
                     }), 1);
            t.restart();
            model.setEntries(entries);
            diffed += ms(t);
            QCOMPARE(model.rowCount(), shown);
            QCOMPARE(model.entryIds().first(), fresh.id);
        }
        qInfo("%d shown: the first time %.2f ms; then per streamed post: merge %.2f ms, "
              "read %.2f ms, update the list %.2f ms", shown, first,
              merged / kRounds, read / kRounds, diffed / kRounds);
    }

    void removingOneAuthor()
    {
        QElapsedTimer t;
        t.start();
        const int removed = repo_->removeStatusesByAuthor(kAccount, QStringLiteral("7"));
        qInfo("removing one author's %d entries: %.2f ms", removed, ms(t));
        QVERIFY(removed > 100);
    }
};

QTEST_MAIN(TestSyncPerformance)
#include "tst_SyncPerformance.moc"

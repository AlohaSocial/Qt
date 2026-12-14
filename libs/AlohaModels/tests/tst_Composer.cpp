// SPDX-License-Identifier: GPL-3.0-or-later
// 07 §2 — character counting against both a 500- and a 5000-character server,
// and the three games, which must behave exactly as the web app's do.

#include <QTest>

#include "aloha/models/ComposerText.h"

using namespace aloha::models;

namespace {

/// The result emojis are surrogate pairs, so the payload starts after the
/// first space rather than at a fixed index.
QString payload(const QString& result)
{
    const qsizetype space = result.indexOf(u' ');
    return space < 0 ? result : result.sliced(space + 1);
}

ServerLimits mastodon()
{
    ServerLimits l;
    l.maxCharacters = 500;
    l.charactersReservedPerUrl = 23;
    return l;
}

ServerLimits nextcloud()
{
    ServerLimits l;
    l.maxCharacters = 5000;
    l.charactersReservedPerUrl = 23;
    return l;
}

}  // namespace

class TestComposer : public QObject {
    Q_OBJECT

private slots:
    // ---- Character counting ---------------------------------------------

    void plainTextCountsItsCharacters()
    {
        QCOMPARE(ComposerText::characterCount(QStringLiteral("hello"), {}, mastodon()), 5);
        QCOMPARE(ComposerText::characterCount({}, {}, mastodon()), 0);
    }

    void aUrlCostsAFixedAmountWhateverItsLength()
    {
        // 07 §2 — the server reserves a fixed cost per URL, so a long link
        // must not push a post over a limit it is actually under.
        const QString shortUrl = QStringLiteral("https://a.example");
        const QString longUrl =
            QStringLiteral("https://example.org/a/very/long/path?with=query&and=more");
        QCOMPARE(ComposerText::characterCount(shortUrl, {}, mastodon()), 23);
        QCOMPARE(ComposerText::characterCount(longUrl, {}, mastodon()), 23);
    }

    void severalUrlsEachCostTheReservedAmount()
    {
        const QString body =
            QStringLiteral("see https://a.example and https://b.example");
        // "see " + " and " = 9 characters of text, plus two URLs.
        QCOMPARE(ComposerText::characterCount(body, {}, mastodon()), 9 + 23 * 2);
    }

    void theSpoilerCountsAgainstTheSameBudget()
    {
        QCOMPARE(ComposerText::characterCount(QStringLiteral("body"),
                                              QStringLiteral("cw"), mastodon()),
                 6);
    }

    void theLimitIsTheServersNotTheClients()
    {
        const QString body(600, u'a');
        QCOMPARE(ComposerText::characterCount(body, {}, mastodon()), 600);
        QVERIFY(ComposerText::characterCount(body, {}, mastodon())
                > mastodon().maxCharacters);
        QVERIFY(ComposerText::characterCount(body, {}, nextcloud())
                < nextcloud().maxCharacters);
    }

    // ---- The three games -------------------------------------------------

    void diceIsReplacedByItsResult()
    {
        const QString out = ComposerText::playGames(QStringLiteral("/dice"));
        QVERIFY2(out.startsWith(QStringLiteral("🎲 ")), qPrintable(out));
        const int value = payload(out).toInt();
        QVERIFY(value >= 1 && value <= 6);
        // What travels is plain text: no command survives into the post.
        QVERIFY(!out.contains(QStringLiteral("/dice")));
    }

    void diceTakesASideCountAndClampsIt()
    {
        for (int i = 0; i < 40; ++i) {
            const int v = payload(ComposerText::playGames(
                              QStringLiteral("/dice 20"))).toInt();
            QVERIFY(v >= 1 && v <= 20);
        }
        // Clamped to 2…1000 rather than refused.
        const int one = payload(ComposerText::playGames(
                            QStringLiteral("/dice 1"))).toInt();
        QVERIFY(one >= 1 && one <= ComposerText::kMinDiceSides);
        const int huge = payload(ComposerText::playGames(
                             QStringLiteral("/dice 99999"))).toInt();
        QVERIFY(huge >= 1 && huge <= ComposerText::kMaxDiceSides);
    }

    void flipIsHeadsOrTails()
    {
        QSet<QString> seen;
        for (int i = 0; i < 60; ++i) {
            const QString out = ComposerText::playGames(QStringLiteral("/flip"));
            QVERIFY(out == QStringLiteral("🪙 heads")
                    || out == QStringLiteral("🪙 tails"));
            seen.insert(out);
        }
        // Both faces should turn up over sixty flips; a coin that never
        // changes is not a coin.
        QCOMPARE(seen.size(), 2);
    }

    void pickChoosesFromCommasOrTheWordOr()
    {
        const QStringList options{QStringLiteral("pizza"), QStringLiteral("pasta"),
                                  QStringLiteral("salad")};
        for (int i = 0; i < 30; ++i) {
            const QString out =
                ComposerText::playGames(QStringLiteral("/pick pizza, pasta, salad"));
            QVERIFY(out.startsWith(QStringLiteral("🎯 ")));
            QVERIFY2(options.contains(payload(out)), qPrintable(out));
        }
        const QString orForm =
            ComposerText::playGames(QStringLiteral("/pick tea or coffee"));
        QVERIFY(orForm == QStringLiteral("🎯 tea")
                || orForm == QStringLiteral("🎯 coffee"));
    }

    void pickIsNotAGameWithFewerThanTwoOptions()
    {
        // Left exactly as written rather than "chosen".
        const QString out = ComposerText::playGames(QStringLiteral("/pick lonely"));
        QCOMPARE(out, QStringLiteral("/pick lonely"));
    }

    void pickRunsToTheEndOfItsLineOnly()
    {
        const QString out =
            ComposerText::playGames(QStringLiteral("/pick a, b\nsecond line"));
        QVERIFY(out.contains(QStringLiteral("second line")));
        QVERIFY(out.startsWith(QStringLiteral("🎯 ")));
    }

    void aCommandIsOnlyACommandAtAWordBoundary()
    {
        // 07 §2 — a link containing /dice is left alone.
        const QString url = QStringLiteral("https://example.org/dice");
        QCOMPARE(ComposerText::playGames(url), url);
        QCOMPARE(ComposerText::playGames(QStringLiteral("x/flip")),
                 QStringLiteral("x/flip"));
    }

    void commandsAfterASpaceOrNewlineDoPlay()
    {
        QVERIFY(ComposerText::playGames(QStringLiteral("roll: /dice"))
                    .contains(QStringLiteral("🎲")));
        QVERIFY(ComposerText::playGames(QStringLiteral("line\n/flip"))
                    .contains(QStringLiteral("🪙")));
    }

    void severalGamesInOnePostAllPlay()
    {
        const QString out =
            ComposerText::playGames(QStringLiteral("/dice and /flip and /pick a, b"));
        QVERIFY(out.contains(QStringLiteral("🎲")));
        QVERIFY(out.contains(QStringLiteral("🪙")));
        QVERIFY(out.contains(QStringLiteral("🎯")));
        QVERIFY(!out.contains(u'/'));
    }

    void textWithoutCommandsIsUntouched()
    {
        const QString body = QStringLiteral("nothing to play here");
        QCOMPARE(ComposerText::playGames(body), body);
        QVERIFY(ComposerText::pendingGames(body).isEmpty());
    }

    void pendingGamesNamesThemWithoutRolling()
    {
        const QStringList pending =
            ComposerText::pendingGames(QStringLiteral("/dice then /flip"));
        QCOMPARE(pending.size(), 2);
        QVERIFY(pending.contains(QStringLiteral("/dice")));
        QVERIFY(pending.contains(QStringLiteral("/flip")));
        // A URL containing a command name is not a pending game.
        QVERIFY(ComposerText::pendingGames(
                    QStringLiteral("https://example.org/dice")).isEmpty());
    }
};

QTEST_MAIN(TestComposer)
#include "tst_Composer.moc"

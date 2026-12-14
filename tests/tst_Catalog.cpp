// SPDX-License-Identifier: GPL-3.0-or-later
// 12 §4 — the English catalog carries the singular of every plural-aware
// string, because Qt takes it from a translation and nowhere else: without an
// entry, "%n minutes" reads "1 minutes". This replays the compiled catalog
// the app embeds, so a source string edited without its entry fails here
// rather than on someone's screen.

#include <QTest>
#include <QTranslator>

class TestCatalog : public QObject {
    Q_OBJECT

private:
    QTranslator english_;
    QTranslator german_;

private slots:
    void initTestCase()
    {
        QVERIFY2(english_.load(QStringLiteral(ALOHA_EN_QM)),
                 "the compiled English catalog is missing; build release_translations");
        QVERIFY2(german_.load(QStringLiteral(ALOHA_DE_QM)), "the compiled German catalog is missing");
    }

    // G108 — German is complete, the menus are translated through their own
    // context, and plurals pick the right form.
    void germanMenusAndActionsAreTranslated()
    {
        QCOMPARE(german_.translate("ActionTable", "File"), QStringLiteral("Datei"));
        QCOMPARE(german_.translate("ActionTable", "New Post"), QStringLiteral("Neuer Beitrag"));
        QCOMPARE(german_.translate("ActionTable", "Quit"), QStringLiteral("Beenden"));
    }

    void germanPluralsPickTheirForm()
    {
        const char* context = "aloha::ui::SessionController";
        QCOMPARE(german_.translate(context, "%n post(s)", nullptr, 1), QStringLiteral("%n Beitrag"));
        QCOMPARE(german_.translate(context, "%n post(s)", nullptr, 4), QStringLiteral("%n Beiträge"));
    }

    void contextsThatLupdateMissedAreTranslated()
    {
        QCOMPARE(german_.translate("aloha::intelligence::ServerTranslationService",
                                   "Not connected to a server."),
                 QStringLiteral("Nicht mit einem Server verbunden."));
    }

    void theBreakReminderBodyHasASingular()
    {
        const char* source =
            "You have been scrolling for %n minutes. Maybe stretch, look away from the "
            "screen for a moment, or come back later.";
        QCOMPARE(english_.translate("BreakReminder", source, "", 1),
                 QStringLiteral("You have been scrolling for %n minute. Maybe stretch, "
                                "look away from the screen for a moment, or come back "
                                "later."));
        QCOMPARE(english_.translate("BreakReminder", source, "", 30), QString::fromLatin1(source));
    }

    void anOffListBreakReminderLengthHasASingular()
    {
        const char* context = "aloha::ui::BreakReminderPreference";
        QCOMPARE(english_.translate(context, "%n minutes", nullptr, 1),
                 QStringLiteral("%n minute"));
        QCOMPARE(english_.translate(context, "%n minutes", nullptr, 20),
                 QStringLiteral("%n minutes"));
    }

    void batchFivePluralsHaveASingular()
    {
        QCOMPARE(english_.translate("aloha::ui::SignInController", "%Ln people", nullptr, 1),
                 QStringLiteral("%Ln person"));
        QCOMPARE(english_.translate("aloha::ui::ProfileController",
                                    "Followed by %1 and %n other(s) you follow", nullptr, 1),
                 QStringLiteral("Followed by %1 and %n other you follow"));
        QCOMPARE(english_.translate("aloha::ui::ProfileController",
                                    "Followed by %1 and %n other(s) you follow", nullptr, 3),
                 QStringLiteral("Followed by %1 and %n others you follow"));
    }
};

QTEST_GUILESS_MAIN(TestCatalog)
#include "tst_Catalog.moc"

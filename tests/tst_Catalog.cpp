// SPDX-License-Identifier: GPL-3.0-or-later
// 12 §4 — the English catalog carries the singular of every plural-aware
// string, because Qt takes it from a translation and nowhere else: without an
// entry, "%n minutes" reads "1 minutes". This replays the compiled catalog
// the app embeds, so a source string edited without its entry fails here
// rather than on someone's screen.

#include <QFile>
#include <QRegularExpression>
#include <QTest>
#include <QTranslator>
#include <QXmlStreamReader>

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

    void focusModeLabelsAreTranslated()
    {
        QCOMPARE(german_.translate("ActionTable", "Toggle Focus Mode"),
                 QStringLiteral("Fokusmodus ein/aus"));
        for (const char* context : {"Sidebar", "TrayPopover"}) {
            QCOMPARE(german_.translate(context, "Turn on Focus mode"), QStringLiteral("Fokusmodus aktivieren"));
            QCOMPARE(german_.translate(context, "Turn off Focus mode"), QStringLiteral("Fokusmodus deaktivieren"));
        }
        QCOMPARE(german_.translate("SettingsWindow", "Focus mode (reduce distractions)"),
                 QStringLiteral("Fokusmodus (weniger Ablenkung)"));
    }

    void compatibilityCopyIsTranslated()
    {
        QCOMPARE(german_.translate("SignInView",
                                   "Works with Aloha Social (via Nextcloud) and other Fediverse "
                                   "servers with a compatible Mastodon API."),
                 QStringLiteral("Funktioniert mit Aloha Social (über Nextcloud) und anderen "
                                "Fediverse-Servern mit kompatibler Mastodon-API."));
        QCOMPARE(german_.translate("SignInView",
                                   "Sign in to Aloha Social or another Mastodon-compatible Fediverse server."),
                 QStringLiteral("Melde dich bei Aloha Social oder einem anderen Mastodon-kompatiblen "
                                "Fediverse-Server an."));
        QCOMPARE(german_.translate("aloha::ui::SignInController",
                                   "Could not find Aloha Social or a Mastodon-compatible API at that address."),
                 QStringLiteral("Unter dieser Adresse wurde weder Aloha Social noch eine kompatible "
                                "Mastodon-API gefunden."));
        QCOMPARE(german_.translate("SettingsWindow",
                                   "Available features depend on your server. Features that Aloha Social "
                                   "cannot detect are unavailable in this app."),
                 QStringLiteral("Welche Funktionen verfügbar sind, hängt von deinem Server ab. "
                                "Funktionen, die Aloha Social nicht erkennen kann, sind in dieser "
                                "App nicht verfügbar."));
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

    void favoritesAreCounted()
    {
        const char* context = "NotificationDelivery";
        QCOMPARE(english_.translate(context, "%n favorites", nullptr, 1), QStringLiteral("%n favorite"));
        QCOMPARE(german_.translate(context, "%n favorites", nullptr, 1), QStringLiteral("%n Favorit"));
        QCOMPARE(german_.translate(context, "%n favorites", nullptr, 2), QStringLiteral("%n Favoriten"));
    }

    /// The words are the ones the web and the other Aloha apps use; every
    /// string of the app is in the German catalog.
    void noStringUsesAnotherWord()
    {
        QFile file(QStringLiteral(ALOHA_DE_TS));
        QVERIFY(file.open(QIODevice::ReadOnly));
        static const QRegularExpression other(QStringLiteral(
            "\\b(likes|liked|unlike[sd]?|favourite[sd]?|quiet public|stor(y|ys|ies)|gefällt mir)\\b|^(like|gesichert)$"),
            QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption);
        QXmlStreamReader xml(&file);
        int read = 0;
        while (!xml.atEnd()) {
            if (xml.readNext() != QXmlStreamReader::StartElement
                || (xml.name() != u"source" && xml.name() != u"translation")) {
                continue;
            }
            if (xml.name() == u"translation" && xml.attributes().hasAttribute(u"type")) {
                QFAIL(qPrintable(QStringLiteral("not translated, line %1").arg(xml.lineNumber())));
            }
            const QString text = xml.readElementText(QXmlStreamReader::IncludeChildElements).trimmed();
            ++read;
            QVERIFY2(!other.match(text).hasMatch(), qPrintable(text));
        }
        QVERIFY(!xml.hasError());
        QVERIFY(read > 4000);
    }

    void batchFivePluralsHaveASingular()
    {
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

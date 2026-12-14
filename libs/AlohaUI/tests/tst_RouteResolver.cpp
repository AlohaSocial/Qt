// SPDX-License-Identifier: GPL-3.0-or-later
// G08 — every launch form resolves to what it asks for.
#include "aloha/ui/RouteResolver.h"

#include <QTemporaryDir>
#include <QFile>
#include <QTest>

using aloha::ui::LaunchAction;
using aloha::ui::resolveLaunch;

class RouteResolverTest : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void aPlainLaunchOnlyShowsTheWindow()
    {
        const auto a = resolveLaunch({QStringLiteral("alohasocial")});
        QCOMPARE(a.size(), 1);
        QCOMPARE(a.first().kind, LaunchAction::Kind::Show);
    }

    void composeTakesItsText()
    {
        const auto a = resolveLaunch({QStringLiteral("alohasocial"), QStringLiteral("--compose"),
                                      QStringLiteral("Hello there")});
        QCOMPARE(a.size(), 1);
        QCOMPARE(a.first().kind, LaunchAction::Kind::Compose);
        QCOMPARE(a.first().text, QStringLiteral("Hello there"));
    }

    void theSchemeComposesWithTextAndLink()
    {
        const auto a = resolveLaunch({QStringLiteral("x"),
            QStringLiteral("alohasocial://compose?text=Look%20at%20this&url=https%3A%2F%2Fexample.org%2Fa")});
        QCOMPARE(a.first().kind, LaunchAction::Kind::Compose);
        QCOMPARE(a.first().text, QStringLiteral("Look at this https://example.org/a"));
    }

    void theSchemeOpensTagsProfilesAndPosts()
    {
        const auto a = resolveLaunch({QStringLiteral("x"), QStringLiteral("alohasocial://tag/photography"),
                                      QStringLiteral("alohasocial://profile/@frank@example.org"),
                                      QStringLiteral("alohasocial://settings")});
        QCOMPARE(a.size(), 3);
        QCOMPARE(a.at(0).kind, LaunchAction::Kind::Tag);
        QCOMPARE(a.at(0).text, QStringLiteral("photography"));
        QCOMPARE(a.at(1).kind, LaunchAction::Kind::Open);
        QCOMPARE(a.at(1).text, QStringLiteral("@frank@example.org"));
        QCOMPARE(a.at(2).kind, LaunchAction::Kind::Settings);
    }

    void webLinksAndOpenAreOpened()
    {
        const auto a = resolveLaunch({QStringLiteral("x"), QStringLiteral("--open"),
                                      QStringLiteral("https://example.org/@a/1"),
                                      QStringLiteral("https://example.org/@b")});
        QCOMPARE(a.size(), 2);
        QCOMPARE(a.at(0).kind, LaunchAction::Kind::Open);
        QCOMPARE(a.at(1).text, QStringLiteral("https://example.org/@b"));
    }

    void optionValuesAreNotLinks()
    {
        const auto a = resolveLaunch({QStringLiteral("x"), QStringLiteral("--connect"),
                                      QStringLiteral("https://example.org"), QStringLiteral("--background")});
        QCOMPARE(a.size(), 1);
        QCOMPARE(a.first().kind, LaunchAction::Kind::Show);
    }

    void mediaFilesBecomeAttachmentsOthersAreIgnored()
    {
        QTemporaryDir dir;
        for (const char* name : {"beach.jpg", "notes.txt"}) {
            QFile f(dir.filePath(QString::fromLatin1(name)));
            QVERIFY(f.open(QIODevice::WriteOnly));
        }
        const auto a = resolveLaunch({QStringLiteral("x"), QStringLiteral("beach.jpg"),
                                      QStringLiteral("notes.txt"), QStringLiteral("missing.png")},
                                     dir.path());
        QCOMPARE(a.size(), 1);
        QCOMPARE(a.first().kind, LaunchAction::Kind::Compose);
        QCOMPARE(a.first().files, QStringList{QUrl::fromLocalFile(dir.filePath(QStringLiteral("beach.jpg"))).toString()});
    }
};

QTEST_GUILESS_MAIN(RouteResolverTest)
#include "tst_RouteResolver.moc"

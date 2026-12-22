// SPDX-License-Identifier: GPL-3.0-or-later
// 05 §5 — a link from another server does only what its kind allows.
#include "aloha/html/LinkSafety.h"

#include <QTest>

using aloha::html::LinkPermission;
using aloha::html::linkPermission;
using aloha::html::claimedHost;
using aloha::html::hostMatches;
using aloha::html::textNamesAccount;

class LinkSafetyTest : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void permission_data()
    {
        QTest::addColumn<QString>("url");
        QTest::addColumn<int>("expected");
        const auto open = static_cast<int>(LinkPermission::Open);
        const auto ask = static_cast<int>(LinkPermission::Ask);
        const auto never = static_cast<int>(LinkPermission::Never);
        QTest::newRow("https") << "https://news.example/story" << open;
        QTest::newRow("http") << "http://news.example/" << open;
        QTest::newRow("HTTPS upper case") << "HTTPS://news.example/" << open;
        QTest::newRow("https without host") << "https:///nowhere" << never;
        QTest::newRow("mail") << "mailto:someone@example.org" << ask;
        QTest::newRow("phone") << "tel:+49123" << ask;
        QTest::newRow("smb share") << "smb://fileserver/share" << ask;
        QTest::newRow("another app") << "zoommtg://zoom.us/join?confno=1" << ask;
        QTest::newRow("the app's own") << "alohasocial://compose?text=hi" << never;
        QTest::newRow("file") << "file:///etc/passwd" << never;
        QTest::newRow("javascript") << "javascript:alert(1)" << never;
        QTest::newRow("data") << "data:text/html,<b>x</b>" << never;
        QTest::newRow("relative") << "/@someone" << never;
        QTest::newRow("empty") << "" << never;
    }
    void permission()
    {
        QFETCH(QString, url);
        QFETCH(int, expected);
        QCOMPARE(static_cast<int>(linkPermission(QUrl(url))), expected);
    }

    void whatALinksTextClaims_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("host");
        QTest::newRow("address") << "https://www.Example.com/page" << "www.example.com";
        QTest::newRow("bare") << " example.com/page " << "example.com";
        QTest::newRow("port") << "example.com:8080/x" << "example.com";
        QTest::newRow("handle") << "@bob@trusted.test" << "trusted.test";
        QTest::newRow("local handle") << "@bob" << QString();
        QTest::newRow("words") << "this article" << QString();
        QTest::newRow("a version") << "v2.0" << QString();
        QTest::newRow("empty") << "" << QString();
    }
    void whatALinksTextClaims()
    {
        QFETCH(QString, text);
        QFETCH(QString, host);
        QCOMPARE(claimedHost(text).value_or(QString()), host);
    }

    void aHostIsHonestAboutItself()
    {
        QVERIFY(hostMatches(QStringLiteral("www.example.com"), QStringLiteral("example.com")));
        QVERIFY(hostMatches(QStringLiteral("blog.example.com"), QStringLiteral("Example.com")));
        QVERIFY(!hostMatches(QStringLiteral("example.com"), QStringLiteral("blog.example.com")));
        QVERIFY(!hostMatches(QStringLiteral("notexample.com"), QStringLiteral("example.com")));
        // A Cyrillic first letter is another host, however it looks.
        QVERIFY(!hostMatches(QStringLiteral("\u0430pple.com"), QStringLiteral("apple.com")));
        QVERIFY(hostMatches(QStringLiteral("xn--mnchen-3ya.example"),
                            QStringLiteral("m\u00fcnchen.example")));
    }

    void aMentionNamesItsAccount()
    {
        const QUrl url(QStringLiteral("https://social.example.test/users/carol"));
        const QString acct = QStringLiteral("carol@example.test");
        QVERIFY(textNamesAccount(u"@carol", acct, url));
        QVERIFY(textNamesAccount(u"@Carol@example.test", acct, url));
        QVERIFY(textNamesAccount(u"@carol@social.example.test", acct, url));
        QVERIFY(!textNamesAccount(u"@bob", acct, url));
        QVERIFY(!textNamesAccount(u"@carol@bank.example", acct, url));
        QVERIFY(!textNamesAccount(u"", acct, url));
    }
};

QTEST_GUILESS_MAIN(LinkSafetyTest)
#include "tst_LinkSafety.moc"

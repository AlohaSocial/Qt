// SPDX-License-Identifier: GPL-3.0-or-later
// 05 §5 — a link from another server does only what its kind allows.
#include "aloha/html/LinkSafety.h"

#include <QTest>

using aloha::html::LinkPermission;
using aloha::html::linkPermission;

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
};

QTEST_GUILESS_MAIN(LinkSafetyTest)
#include "tst_LinkSafety.moc"

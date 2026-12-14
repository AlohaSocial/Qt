// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/platform/SystemLook.h"
#include "aloha/platform/WindowChrome.h"

#include <QDir>
#include <QTemporaryDir>
#include <QTest>

using namespace aloha::platform;

class TestSystemLook : public QObject {
    Q_OBJECT

private Q_SLOTS:
    void desktopsGetTheirLook_data();
    void desktopsGetTheirLook();
    void stylesFallBack();
    void installedStylesAreFound();
    void buttonLayout_data();
    void buttonLayout();
    void gnomeFont();
    void eachLookHasItsChromeMetrics();
};

void TestSystemLook::desktopsGetTheirLook_data()
{
    QTest::addColumn<QString>("os");
    QTest::addColumn<QString>("desktop");
    QTest::addColumn<QString>("override");
    QTest::addColumn<QString>("look");
    QTest::newRow("mac") << "macos" << "" << "" << "mac";
    QTest::newRow("windows") << "windows" << "" << "" << "fluent";
    QTest::newRow("plasma") << "linux" << "KDE" << "" << "breeze";
    QTest::newRow("lxqt") << "linux" << "LXQt" << "" << "breeze";
    QTest::newRow("gnome") << "linux" << "GNOME" << "" << "adwaita";
    QTest::newRow("ubuntu") << "linux" << "ubuntu:GNOME" << "" << "adwaita";
    QTest::newRow("cinnamon") << "linux" << "X-Cinnamon" << "" << "adwaita";
    QTest::newRow("unknown") << "linux" << "" << "" << "adwaita";
    QTest::newRow("override") << "linux" << "GNOME" << "Breeze" << "breeze";
    QTest::newRow("bad override") << "windows" << "" << "aqua" << "fluent";
}

void TestSystemLook::desktopsGetTheirLook()
{
    QFETCH(QString, os);
    QFETCH(QString, desktop);
    QFETCH(QString, override);
    QFETCH(QString, look);
    QCOMPARE(lookFor(os, desktop, override), look);
}

void TestSystemLook::stylesFallBack()
{
    const QStringList all{QStringLiteral("FluentWinUI3"), QStringLiteral("org.kde.desktop")};
    QCOMPARE(quickStyleFor(QStringLiteral("fluent"), all), QStringLiteral("FluentWinUI3"));
    QCOMPARE(quickStyleFor(QStringLiteral("breeze"), all), QStringLiteral("org.kde.desktop"));
    QCOMPARE(quickStyleFor(QStringLiteral("adwaita"), all), QStringLiteral("AlohaStyle"));
    QCOMPARE(quickStyleFor(QStringLiteral("mac"), all), QStringLiteral("AlohaStyle"));
    // Plasma without qqc2-desktop-style, an old Qt without Fluent.
    QCOMPARE(quickStyleFor(QStringLiteral("breeze"), {}), QStringLiteral("AlohaStyle"));
    QCOMPARE(quickStyleFor(QStringLiteral("fluent"), {}), QStringLiteral("AlohaStyle"));
    // An override only counts when it can load.
    QCOMPARE(quickStyleFor(QStringLiteral("breeze"), all, QStringLiteral("Fusion")),
             QStringLiteral("Fusion"));
    QCOMPARE(quickStyleFor(QStringLiteral("breeze"), {}, QStringLiteral("org.kde.desktop")),
             QStringLiteral("AlohaStyle"));
}

void TestSystemLook::installedStylesAreFound()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QVERIFY(installedQuickStyles({dir.path()}).isEmpty());
    QDir(dir.path()).mkpath(QStringLiteral("org/kde/desktop"));
    QFile qmldir(dir.filePath(QStringLiteral("org/kde/desktop/qmldir")));
    QVERIFY(qmldir.open(QIODevice::WriteOnly));
    qmldir.close();
    QCOMPARE(installedQuickStyles({QStringLiteral("qrc:/qt/qml"), dir.path()}),
             QStringList{QStringLiteral("org.kde.desktop")});
}

void TestSystemLook::buttonLayout_data()
{
    QTest::addColumn<QString>("layout");
    QTest::addColumn<QStringList>("left");
    QTest::addColumn<QStringList>("right");
    QTest::newRow("gnome default") << "appmenu:close" << QStringList{} << QStringList{"close"};
    QTest::newRow("all right") << ":minimize,maximize,close" << QStringList{}
                               << QStringList{"minimize", "maximize", "close"};
    QTest::newRow("mac-like") << "close,minimize,maximize:" << QStringList{"close", "minimize", "maximize"}
                              << QStringList{};
    QTest::newRow("no colon") << "close" << QStringList{} << QStringList{"close"};
    QTest::newRow("junk") << "icon,spacer:close,close,shade" << QStringList{} << QStringList{"close"};
}

void TestSystemLook::buttonLayout()
{
    QFETCH(QString, layout);
    QFETCH(QStringList, left);
    QFETCH(QStringList, right);
    const WindowButtons buttons = parseButtonLayout(layout);
    QCOMPARE(buttons.left, left);
    QCOMPARE(buttons.right, right);
}

void TestSystemLook::gnomeFont()
{
    QFont font = parseGnomeFont(QStringLiteral("Adwaita Sans 11"));
    QCOMPARE(font.family(), QStringLiteral("Adwaita Sans"));
    QCOMPARE(font.pointSizeF(), 11.0);
    font = parseGnomeFont(QStringLiteral("Cantarell Bold Italic 10.5"));
    QCOMPARE(font.family(), QStringLiteral("Cantarell"));
    QVERIFY(font.bold());
    QVERIFY(font.italic());
    QCOMPARE(font.pointSizeF(), 10.5);
}

void TestSystemLook::eachLookHasItsChromeMetrics()
{
    // 05 §2 — WinUI 3's 48 px command bar and 4 px corners, libadwaita's
    // 47 px header bars (the title bar only where GNOME has no system
    // frame), Breeze's 42 px toolbars.
    const ChromeMetrics fluent = lookMetrics(QStringLiteral("fluent"), true);
    QCOMPARE(fluent.toolbarHeight, 48);
    QCOMPARE(fluent.cornerRadius, 4);
    QVERIFY(!fluent.headerBar);
    const ChromeMetrics gnome = lookMetrics(QStringLiteral("adwaita"), true);
    QCOMPARE(gnome.toolbarHeight, 47);
    QVERIFY(gnome.headerBar);
    QVERIFY(gnome.contentUnderTitleBar);
    const ChromeMetrics framed = lookMetrics(QStringLiteral("adwaita"), false);
    QVERIFY(!framed.headerBar);
    QVERIFY(!framed.contentUnderTitleBar);
    const ChromeMetrics breeze = lookMetrics(QStringLiteral("breeze"), true);
    QCOMPARE(breeze.toolbarHeight, 42);
    QCOMPARE(breeze.cornerRadius, 5);
    QVERIFY(!breeze.headerBar);
    const ChromeMetrics other = lookMetrics(QStringLiteral("mac"), true);
    QCOMPARE(other.toolbarHeight, ChromeMetrics{}.toolbarHeight);
    QVERIFY(!other.headerBar);
}

QTEST_GUILESS_MAIN(TestSystemLook)
#include "tst_SystemLook.moc"

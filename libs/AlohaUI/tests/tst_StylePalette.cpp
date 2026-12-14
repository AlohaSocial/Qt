// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/design/Tokens.h"
#include "aloha/ui/StylePalette.h"

#include <QTest>

using namespace aloha;

class TestStylePalette : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void legibleEverywhere_data();
    void legibleEverywhere();
    void linksAreTheAccent();
};

void TestStylePalette::legibleEverywhere_data()
{
    QTest::addColumn<int>("look");
    QTest::addColumn<bool>("dark");
    for (int look = 0; look <= 3; ++look) {
        for (const bool dark : {false, true}) {
            QTest::addRow("look%d-%s", look, dark ? "dark" : "light") << look << dark;
        }
    }
}

void TestStylePalette::legibleEverywhere()
{
    QFETCH(int, look);
    QFETCH(bool, dark);
    const design::Palette tokens = design::Palette::forLook(static_cast<design::Look>(look), dark);
    const QPalette p = ui::paletteFor(tokens, dark);
    const auto check = [&p](QPalette::ColorRole fg, QPalette::ColorRole bg, double target) {
        const double ratio = design::contrastRatio(p.color(QPalette::Active, fg),
                                                   p.color(QPalette::Active, bg));
        QVERIFY2(ratio >= target, qPrintable(QStringLiteral("%1 on %2: %3")
                                                 .arg(int(fg)).arg(int(bg)).arg(ratio)));
    };
    check(QPalette::Text, QPalette::Base, 4.5);
    check(QPalette::WindowText, QPalette::Window, 4.5);
    check(QPalette::ButtonText, QPalette::Button, 4.5);
    check(QPalette::HighlightedText, QPalette::Highlight, 3.0);
    check(QPalette::ToolTipText, QPalette::ToolTipBase, 4.5);
    QCOMPARE(p.color(QPalette::Window).lightness() < 128, dark);
}

void TestStylePalette::linksAreTheAccent()
{
    const design::Palette tokens = design::Palette::forLook(design::Look::Adwaita, false);
    const QPalette p = ui::paletteFor(tokens, false);
    QCOMPARE(p.color(QPalette::Link), tokens.accent);
    QCOMPARE(p.color(QPalette::Accent), tokens.accent);
}

QTEST_GUILESS_MAIN(TestStylePalette)
#include "tst_StylePalette.moc"

// SPDX-License-Identifier: MIT
#include "aloha/design/DesignTokens.h"
#include "aloha/design/Tokens.h"

#include <QSignalSpy>
#include <QTest>

using namespace aloha::design;

class TestDesign : public QObject {
    Q_OBJECT

private Q_SLOTS:
    void luminanceAnchors();
    void contrastIsSymmetric();
    void bodyTextMeetsAA_data();
    void bodyTextMeetsAA();
    void meaningColoursMeetLargeAA_data();
    void meaningColoursMeetLargeAA();
    void separatorIsVisible();
    void textScaleIsClamped();
    void tokensFollowTheScheme();
};

void TestDesign::luminanceAnchors()
{
    // The two ends of the transfer function, which is where an inverted
    // gamma term would show up first.
    QCOMPARE(relativeLuminance(QColor(Qt::white)), 1.0);
    QCOMPARE(relativeLuminance(QColor(Qt::black)), 0.0);
    // Black on white is WCAG's maximum, 21:1.
    QVERIFY(qAbs(contrastRatio(Qt::black, Qt::white) - 21.0) < 0.01);
}

void TestDesign::contrastIsSymmetric()
{
    const Palette p = Palette::light();
    QCOMPARE(contrastRatio(p.label, p.background),
             contrastRatio(p.background, p.label));
}

void TestDesign::bodyTextMeetsAA_data()
{
    QTest::addColumn<bool>("dark");
    QTest::addColumn<QString>("role");

    for (const bool dark : {false, true}) {
        const char* scheme = dark ? "dark" : "light";
        for (const char* role : {"label", "secondaryLabel", "tertiaryLabel"}) {
            QTest::newRow(qPrintable(QStringLiteral("%1/%2").arg(
                              QLatin1String(scheme), QLatin1String(role))))
                << dark << QString::fromLatin1(role);
        }
    }
}

void TestDesign::bodyTextMeetsAA()
{
    QFETCH(bool, dark);
    QFETCH(QString, role);

    const Palette p = Palette::forScheme(dark);
    const QColor colour = role == QLatin1String("label")          ? p.label
                        : role == QLatin1String("secondaryLabel") ? p.secondaryLabel
                                                                  : p.tertiaryLabel;

    // 12 §3 — every one of the three carries text a person has to read. A
    // tertiary label holds handles and timestamps, not decoration, so it is
    // held to the body threshold like the rest.
    const double ratio = contrastRatio(colour, p.background);
    QVERIFY2(ratio >= kContrastBodyAA,
             qPrintable(QStringLiteral("%1 on background is %2:1, needs %3:1")
                            .arg(role, QString::number(ratio, 'f', 2),
                                 QString::number(kContrastBodyAA, 'f', 1))));
}

void TestDesign::meaningColoursMeetLargeAA_data()
{
    QTest::addColumn<bool>("dark");
    QTest::addColumn<QString>("role");

    for (const bool dark : {false, true}) {
        const char* scheme = dark ? "dark" : "light";
        for (const char* role : {"accent", "destructive", "boost", "favourite",
                                 "bookmark"}) {
            QTest::newRow(qPrintable(QStringLiteral("%1/%2").arg(
                              QLatin1String(scheme), QLatin1String(role))))
                << dark << QString::fromLatin1(role);
        }
    }
}

void TestDesign::meaningColoursMeetLargeAA()
{
    QFETCH(bool, dark);
    QFETCH(QString, role);

    const Palette p = Palette::forScheme(dark);
    const QColor colour = role == QLatin1String("accent")      ? p.accent
                        : role == QLatin1String("destructive") ? p.destructive
                        : role == QLatin1String("boost")       ? p.boost
                        : role == QLatin1String("favourite")   ? p.favourite
                                                               : p.bookmark;

    // 05 §3 — these three carry meaning, so they are drawn as glyphs and
    // counts at footnote weight rather than as body text. 3:1 is the
    // threshold that applies, and a colour that cannot reach it is a colour
    // that cannot carry meaning.
    const double ratio = contrastRatio(colour, p.background);
    QVERIFY2(ratio >= kContrastLargeAA,
             qPrintable(QStringLiteral("%1 on background is %2:1, needs %3:1")
                            .arg(role, QString::number(ratio, 'f', 2),
                                 QString::number(kContrastLargeAA, 'f', 1))));
}

void TestDesign::separatorIsVisible()
{
    // A hairline that cannot be seen is a hairline that is not there. 1.2:1
    // is not a WCAG threshold — non-text contrast is 3:1 and a decorative
    // separator is exempt — but a separator below this simply vanishes on a
    // dimmed display, which is the failure this guards.
    for (const bool dark : {false, true}) {
        const Palette p = Palette::forScheme(dark);
        QVERIFY(contrastRatio(p.separator, p.background) >= 1.2);
    }
}

void TestDesign::textScaleIsClamped()
{
    QCOMPARE(TypeScale::clampScale(1.0), 1.0);
    QCOMPARE(TypeScale::clampScale(0.1), TypeScale::kMinScale);
    QCOMPARE(TypeScale::clampScale(99.0), TypeScale::kMaxScale);
    // A NaN reaching the scale would collapse every metric in the tree.
    QCOMPARE(TypeScale::clampScale(std::nan("")), 1.0);
}

void TestDesign::tokensFollowTheScheme()
{
    DesignTokens tokens;
    QSignalSpy spy(&tokens, &DesignTokens::paletteChanged);

    QCOMPARE(tokens.label(), Palette::light().label);
    tokens.setDark(true);
    QCOMPARE(spy.count(), 1);
    QCOMPARE(tokens.label(), Palette::dark().label);
    // Idempotent: a redundant set must not churn every binding in the tree.
    tokens.setDark(true);
    QCOMPARE(spy.count(), 1);
}

QTEST_MAIN(TestDesign)
#include "tst_Design.moc"

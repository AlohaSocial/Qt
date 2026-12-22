// SPDX-License-Identifier: GPL-3.0-or-later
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
    void everyLookMeetsAA_data();
    void everyLookMeetsAA();
    void accentKeepsItsHue();
    void breezeReadsTheColourScheme();
    void meaningColoursStayAloha();
    void tokensFollowTheLook();
    void everyVariantKeepsItsContrast();
    void blackAndDimOnlyChangeDark();
    void textOnTheAccentIsReadable();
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

void TestDesign::textOnTheAccentIsReadable()
{
    // A desktop's accent can be any colour: a yellow one takes black text.
    for (const QColor& accent : {Palette::light().accent, Palette::dark().accent, QColor(0xffc800),
                                 QColor(0x3584e4), QColor(0xe62d42), QColor(0xf0f0f0)}) {
        QVERIFY2(contrastRatio(accentText(accent), accent) >= kContrastLargeAA, qPrintable(accent.name()));
    }
    QCOMPARE(accentText(QColor(0x3584e4)), QColor(Qt::white));
    QCOMPARE(accentText(QColor(0xffc800)), QColor(Qt::black));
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

void TestDesign::everyLookMeetsAA_data()
{
    QTest::addColumn<int>("look");
    QTest::addColumn<bool>("dark");
    QTest::addColumn<QColor>("accent");
    // Accents a desktop can actually hand in: GNOME's yellow and teal,
    // Windows' default blue, and the two that break naive code.
    const QList<QColor> accents{QColor(), QColor(QStringLiteral("#3584e4")),
                                QColor(QStringLiteral("#f6d32d")),
                                QColor(QStringLiteral("#2190a4")),
                                QColor(QStringLiteral("#0078d4")),
                                QColor(Qt::white), QColor(Qt::black)};
    for (int look = 0; look <= 3; ++look) {
        for (const bool dark : {false, true}) {
            for (const QColor& accent : accents) {
                QTest::addRow("look%d-%s-%s", look, dark ? "dark" : "light",
                              accent.isValid() ? qPrintable(accent.name()) : "none")
                    << look << dark << accent;
            }
        }
    }
}

void TestDesign::everyLookMeetsAA()
{
    QFETCH(int, look);
    QFETCH(bool, dark);
    QFETCH(QColor, accent);
    SystemColours system;
    system.accent = accent;
    const Palette p = Palette::forLook(static_cast<Look>(look), dark, system);
    for (const QColor& ground : {p.background, p.surface}) {
        for (const QColor& text : {p.label, p.secondaryLabel, p.tertiaryLabel, p.accent,
                                   p.destructive, p.boost, p.favourite, p.bookmark}) {
            QVERIFY2(contrastRatio(text, ground) >= kContrastBodyAA - 0.01,
                     qPrintable(QStringLiteral("%1 on %2: %3").arg(text.name(), ground.name())
                                    .arg(contrastRatio(text, ground))));
        }
    }
    QVERIFY(contrastRatio(p.separator, p.background) >= 1.1);
    QCOMPARE(p.background.lightness() < 128, dark);
}

void TestDesign::accentKeepsItsHue()
{
    // GNOME's yellow is unreadable as text on white; it is darkened, not
    // swapped for another colour.
    SystemColours system;
    system.accent = QColor(QStringLiteral("#f6d32d"));
    const Palette p = Palette::forLook(Look::Adwaita, false, system);
    QVERIFY(contrastRatio(p.accent, p.background) >= kContrastBodyAA);
    QVERIFY(qAbs(p.accent.hsvHue() - system.accent.hsvHue()) <= 4);
    // A readable accent is used as given.
    system.accent = QColor(QStringLiteral("#1c71d8"));
    QCOMPARE(Palette::forLook(Look::Adwaita, false, system).accent, system.accent);
}

void TestDesign::breezeReadsTheColourScheme()
{
    // A Plasma colour scheme that is neither Breeze nor Breeze Dark.
    SystemColours system;
    system.window = QColor(QStringLiteral("#e8e3d8"));
    system.base = QColor(QStringLiteral("#fffdf6"));
    system.text = QColor(QStringLiteral("#31363b"));
    system.highlight = QColor(QStringLiteral("#2a7a3d"));
    const Palette p = Palette::forLook(Look::Breeze, false, system);
    QCOMPARE(p.background, system.base);
    QCOMPARE(p.sidebarFill, system.window);
    QCOMPARE(p.label, system.text);
    QCOMPARE(p.accent, system.highlight);
}

void TestDesign::meaningColoursStayAloha()
{
    for (const Look look : {Look::Fluent, Look::Adwaita, Look::Breeze}) {
        const Palette p = Palette::forLook(look, false);
        QCOMPARE(p.boost.hsvHue() / 10, Palette::light().boost.hsvHue() / 10);
        QCOMPARE(p.favourite.hsvHue() / 10, Palette::light().favourite.hsvHue() / 10);
    }
}

void TestDesign::tokensFollowTheLook()
{
    DesignTokens tokens;
    QSignalSpy spy(&tokens, &DesignTokens::paletteChanged);
    SystemColours system;
    system.accent = QColor(QStringLiteral("#3584e4"));
    tokens.setLook(Look::Adwaita, system);
    QCOMPARE(spy.count(), 1);
    QCOMPARE(tokens.lookName(), QStringLiteral("adwaita"));
    QCOMPARE(tokens.background(), Palette::forLook(Look::Adwaita, false, system).background);
    tokens.setDark(true);
    QCOMPARE(tokens.background(), Palette::forLook(Look::Adwaita, true, system).background);
    // The default stays Aloha's own palette.
    QCOMPARE(DesignTokens().palette().background, Palette::light().background);
}

void TestDesign::everyVariantKeepsItsContrast()
{
    // G81 — every look × scheme × variant: body text AA, high contrast AAA.
    for (int look = 0; look <= static_cast<int>(Look::Breeze); ++look) {
        for (bool dark : {false, true}) {
            for (int v = 0; v <= static_cast<int>(Variant::Black); ++v) {
                const auto variant = static_cast<Variant>(v);
                const Palette p = Palette::withVariant(
                    Palette::forLook(static_cast<Look>(look), dark), variant, dark);
                const double target = variant == Variant::HighContrast ? 7.0 : 4.5;
                for (const QColor& text : {p.label, p.secondaryLabel, p.tertiaryLabel, p.accent}) {
                    for (const QColor& ground : {p.background, p.surface}) {
                        const double ratio = contrastRatio(text, ground);
                        QVERIFY2(ratio >= target - 0.01,
                                 qPrintable(QStringLiteral("look %1 dark %2 variant %3: %4 on %5 is %6")
                                                .arg(look).arg(dark).arg(v)
                                                .arg(text.name(), ground.name()).arg(ratio)));
                    }
                }
            }
        }
    }
}

void TestDesign::blackAndDimOnlyChangeDark()
{
    const Palette light = Palette::forLook(Look::Adwaita, false);
    QCOMPARE(Palette::withVariant(light, Variant::Black, false).background, light.background);
    QCOMPARE(Palette::withVariant(light, Variant::Dim, false).background, light.background);
    const Palette dark = Palette::forLook(Look::Adwaita, true);
    QCOMPARE(Palette::withVariant(dark, Variant::Black, true).background, QColor(Qt::black));

    DesignTokens tokens;
    QSignalSpy changed(&tokens, &DesignTokens::paletteChanged);
    tokens.setVariantName(QStringLiteral("highContrast"));
    QCOMPARE(tokens.variantName(), QStringLiteral("highContrast"));
    QCOMPARE(changed.count(), 1);
    QCOMPARE(tokens.background(), QColor(Qt::white));
}

QTEST_MAIN(TestDesign)
#include "tst_Design.moc"

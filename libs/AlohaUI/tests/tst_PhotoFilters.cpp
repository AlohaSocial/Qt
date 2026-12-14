// SPDX-License-Identifier: GPL-3.0-or-later
// G50 — the eight photo adjustments do what their names say.
#include "aloha/ui/PhotoFilters.h"

#include <QTest>

using aloha::ui::applyPhotoFilter;
using aloha::ui::photoFilterNames;

class PhotoFiltersTest : public QObject {
    Q_OBJECT
    static QImage sample()
    {
        QImage image(4, 1, QImage::Format_ARGB32);
        image.setPixel(0, 0, qRgba(200, 40, 40, 255));
        image.setPixel(1, 0, qRgba(40, 200, 40, 255));
        image.setPixel(2, 0, qRgba(40, 40, 200, 128));
        image.setPixel(3, 0, qRgba(128, 128, 128, 255));
        return image;
    }
private Q_SLOTS:
    void thereAreEight() { QCOMPARE(photoFilterNames().size(), 8); }

    void originalAndUnknownChangeNothing()
    {
        QCOMPARE(applyPhotoFilter(sample(), QStringLiteral("original")), sample());
        QCOMPARE(applyPhotoFilter(sample(), QStringLiteral("nonsense")), sample());
    }

    void monoAndNoirAreGrey()
    {
        for (const char* name : {"mono", "noir"}) {
            const QImage out = applyPhotoFilter(sample(), QString::fromLatin1(name));
            for (int x = 0; x < out.width(); ++x) {
                const QRgb p = out.pixel(x, 0);
                QCOMPARE(qRed(p), qGreen(p));
                QCOMPARE(qGreen(p), qBlue(p));
            }
        }
    }

    void warmAndCoolLeanTheRightWay()
    {
        const QRgb grey = sample().pixel(3, 0);
        const QRgb warm = applyPhotoFilter(sample(), QStringLiteral("warm")).pixel(3, 0);
        const QRgb cool = applyPhotoFilter(sample(), QStringLiteral("cool")).pixel(3, 0);
        QVERIFY(qRed(warm) > qBlue(warm));
        QVERIFY(qBlue(cool) > qRed(cool));
        QCOMPARE(qRed(grey), qBlue(grey));
    }

    void everyFilterKeepsAlpha()
    {
        for (const QString& name : photoFilterNames()) {
            QCOMPARE(qAlpha(applyPhotoFilter(sample(), name).pixel(2, 0)), 128);
        }
    }
};

QTEST_GUILESS_MAIN(PhotoFiltersTest)
#include "tst_PhotoFilters.moc"

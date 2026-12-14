// SPDX-License-Identifier: GPL-3.0-or-later
// Avatars are round: the corners of the cut picture are see-through, its
// middle is the picture, and a wide picture is cropped, not squeezed.
#include "aloha/ui/RoundImageProvider.h"

#include <QImage>
#include <QTest>

using aloha::ui::RoundImageProvider;

class RoundImageTest : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void theCornersAreClearAndTheMiddleIsThePicture()
    {
        QImage wide(300, 100, QImage::Format_RGB32);
        wide.fill(QColor(200, 40, 40));
        const QImage round = RoundImageProvider::roundCrop(wide, 64);
        QCOMPARE(round.size(), QSize(64, 64));
        QCOMPARE(qAlpha(round.pixel(0, 0)), 0);
        QCOMPARE(qAlpha(round.pixel(63, 63)), 0);
        QCOMPARE(qAlpha(round.pixel(32, 32)), 255);
        QCOMPARE(qRed(round.pixel(32, 32)), 200);
        QCOMPARE(qAlpha(round.pixel(32, 1)), 255);   // the top edge, mid-way, is inside
    }

    void nothingInNothingOut()
    {
        QVERIFY(RoundImageProvider::roundCrop(QImage(), 64).isNull());
        QVERIFY(RoundImageProvider::roundCrop(QImage(10, 10, QImage::Format_RGB32), 0).isNull());
    }
};

QTEST_GUILESS_MAIN(RoundImageTest)
#include "tst_RoundImage.moc"

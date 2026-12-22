// SPDX-License-Identifier: GPL-3.0-or-later
// Avatars are round: the corners of the cut picture are see-through, its
// middle is the picture, and a wide picture is cropped, not squeezed.
#include "aloha/ui/RoundImageProvider.h"

#include <QImage>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QQuickImageProvider>
#include <QSignalSpy>
#include <QTest>

using aloha::ui::RoundImageProvider;

namespace {

/// A reply that never answers by itself, and ends like a real one when it
/// is aborted: finished() is emitted from inside abort().
class SilentReply : public QNetworkReply {
    Q_OBJECT
public:
    SilentReply(const QNetworkRequest& request, QObject* parent) : QNetworkReply(parent)
    {
        setRequest(request);
        setUrl(request.url());
        open(QIODevice::ReadOnly);
    }
    void abort() override
    {
        setError(OperationCanceledError, QStringLiteral("aborted"));
        setFinished(true);
        Q_EMIT finished();
    }

protected:
    qint64 readData(char*, qint64) override { return -1; }
};

class SilentNetwork : public QNetworkAccessManager {
    Q_OBJECT
protected:
    QNetworkReply* createRequest(Operation, const QNetworkRequest& request, QIODevice*) override
    {
        return new SilentReply(request, this);
    }
};

}  // namespace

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

    void aPictureNoLongerWantedIsDroppedWhileItLoads()
    {
        // Scrolling fast through a list deletes requests under way.
        SilentNetwork network;
        RoundImageProvider provider([&network] { return &network; });
        const QString id = QString::fromLatin1(
            QUrl::toPercentEncoding(QStringLiteral("https://e.example/a.png")));
        delete provider.requestImageResponse(id, QSize(32, 32));

        std::unique_ptr<QQuickImageResponse> cancelled(
            provider.requestImageResponse(id, QSize(32, 32)));
        QSignalSpy finished(cancelled.get(), &QQuickImageResponse::finished);
        cancelled->cancel();
        QCOMPARE(finished.size(), 1);   // the image loader waits for it
    }

    void nothingInNothingOut()
    {
        QVERIFY(RoundImageProvider::roundCrop(QImage(), 64).isNull());
        QVERIFY(RoundImageProvider::roundCrop(QImage(10, 10, QImage::Format_RGB32), 0).isNull());
    }
};

QTEST_GUILESS_MAIN(RoundImageTest)
#include "tst_RoundImage.moc"

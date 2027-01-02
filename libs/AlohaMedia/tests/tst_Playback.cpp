// SPDX-License-Identifier: GPL-3.0-or-later
// What the player does at the end of a file, after Stop and before Play. The
// sound is half a second of silence from a server in this process, played
// into libmpv's null output.

#include "aloha/media/MpvPlayer.h"

#include <QRegularExpression>
#include <QTcpServer>
#include <QTcpSocket>
#include <QtTest>

#include <algorithm>

using aloha::media::MpvPlayer;

namespace {

/// A WAV file of silence.
QByteArray silence(double seconds)
{
    constexpr quint32 rate = 8000;
    const auto bytes = static_cast<quint32>(seconds * rate) * 2;
    QByteArray out;
    QDataStream s(&out, QIODevice::WriteOnly);
    s.setByteOrder(QDataStream::LittleEndian);
    s.writeRawData("RIFF", 4);
    s << quint32(36 + bytes);
    s.writeRawData("WAVEfmt ", 8);
    s << quint32(16) << quint16(1) << quint16(1) << rate << quint32(rate * 2) << quint16(2)
      << quint16(16);
    s.writeRawData("data", 4);
    s << bytes;
    out.append(QByteArray(static_cast<qsizetype>(bytes), '\0'));
    return out;
}

class Sounds : public QTcpServer {
public:
    Sounds()
    {
        connect(this, &QTcpServer::newConnection, this, [this] {
            QTcpSocket* socket = nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, socket, [socket] {
                const QByteArray request = socket->readAll();
                const QByteArray body = silence(request.contains("/long") ? 30 : 0.5);
                // As a web server does. Without ranges libmpv can only go to
                // what it has read already.
                static const QRegularExpression range(QStringLiteral("range: bytes=(\\d+)-"),
                                                      QRegularExpression::CaseInsensitiveOption);
                const auto asked = range.match(QString::fromLatin1(request));
                const qsizetype from =
                    std::min(asked.captured(1).toLongLong(), qint64(body.size()) - 1);
                const QByteArray size = QByteArray::number(body.size());
                socket->write((asked.hasMatch()
                                   ? "HTTP/1.1 206 Partial Content\r\nContent-Range: bytes "
                                         + QByteArray::number(from) + '-'
                                         + QByteArray::number(body.size() - 1) + '/' + size + "\r\n"
                                   : QByteArray("HTTP/1.1 200 OK\r\n"))
                              + "Accept-Ranges: bytes\r\nContent-Type: audio/wav\r\nContent-Length: "
                              + QByteArray::number(body.size() - from)
                              + "\r\nConnection: close\r\n\r\n" + body.mid(from));
                socket->disconnectFromHost();
            });
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        });
    }
    [[nodiscard]] QUrl url(const QString& name) const
    {
        return QUrl(QStringLiteral("http://127.0.0.1:%1/%2.wav").arg(serverPort()).arg(name));
    }
};

}  // namespace

class PlaybackTest : public QObject {
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        if (!MpvPlayer::isAvailable()) {
            QSKIP("no libmpv here, as on Windows without a graphics driver");
        }
        qputenv("ALOHA_MPV_AO", "null");
        QVERIFY(sounds_.listen(QHostAddress::LocalHost));
    }

    void nothingPlaysBeforeItIsAsked()
    {
        MpvPlayer player;
        player.setAudioOnly(true);
        player.setSource(sounds_.url(QStringLiteral("long")));
        QTRY_VERIFY(player.isReady());
        QTest::qWait(200);
        QVERIFY(!player.isPlaying());
        QCOMPARE(player.position(), 0.0);
        player.play();
        QTRY_VERIFY(player.position() > 0.1);
        QVERIFY(player.isPlaying());
        player.pause();
        QTRY_VERIFY(!player.isPlaying());
    }

    void theEndIsSaidOnceAndPlayStartsAgain()
    {
        MpvPlayer player;
        player.setAudioOnly(true);
        QSignalSpy finished(&player, &MpvPlayer::finished);
        player.setSource(sounds_.url(QStringLiteral("short")));
        player.play();
        QTRY_COMPARE(finished.count(), 1);
        QVERIFY(!player.isPlaying());
        // The button that says Play plays it again, from the start.
        player.togglePlay();
        QTRY_COMPARE(finished.count(), 2);
        // And the next one of a queue starts by itself.
        player.setSource(sounds_.url(QStringLiteral("next")));
        player.play();
        QTRY_COMPARE(finished.count(), 3);
    }

    void aLoopHasNoEnd()
    {
        MpvPlayer player;
        player.setAudioOnly(true);
        player.setLoop(true);
        QSignalSpy finished(&player, &MpvPlayer::finished);
        player.setSource(sounds_.url(QStringLiteral("short")));
        player.play();
        QSignalSpy moved(&player, &MpvPlayer::positionChanged);
        QTRY_VERIFY(player.isReady());
        QTest::qWait(1500);   // three times its length
        QVERIFY(moved.count() > 0);
        QCOMPARE(finished.count(), 0);
        QVERIFY(player.isPlaying());
    }

    void playAfterStopPlaysTheSameThing()
    {
        MpvPlayer player;
        player.setAudioOnly(true);
        const QUrl url = sounds_.url(QStringLiteral("long"));
        player.setSource(url);
        player.play();
        QTRY_VERIFY(player.position() > 0.1);
        player.stop();
        QTRY_VERIFY(!player.isPlaying());
        QCOMPARE(player.position(), 0.0);
        QTest::qWait(100);
        // The same track chosen again: the source does not change.
        player.setSource(url);
        player.play();
        QVERIFY(player.isPlaying());
        QTRY_VERIFY(player.position() > 0.1);
    }

    void aPlaceAskedForWhileLoadingIsKept()
    {
        MpvPlayer player;
        player.setAudioOnly(true);
        player.setSource(sounds_.url(QStringLiteral("long")));
        player.seek(12);   // Continue watching, a video taken into its own window
        player.play();
        QTRY_VERIFY(player.position() > 11.5);
        QVERIFY(player.position() < 20);
    }

private:
    Sounds sounds_;
};

QTEST_MAIN(PlaybackTest)
#include "tst_Playback.moc"

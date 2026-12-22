// SPDX-License-Identifier: GPL-3.0-or-later
// The video player: which addresses it opens (11 §3), that it plays, and that
// it goes away in the order libmpv demands. Nothing is heard: ALOHA_MPV_AO
// gives mpv an audio output that goes nowhere.
//
// The drawing test needs an OpenGL context, which the offscreen platform has
// not got; it is skipped there. To run it, without a window appearing:
//   QT_QPA_PLATFORM=xcb xvfb-run -a ./tst_AlohaMedia            (Linux)
//   env QT_MAC_DISABLE_FOREGROUND_APPLICATION_TRANSFORM=1
//       QT_QPA_PLATFORM=cocoa ./tst_AlohaMedia                  (macOS, one line)

#include "aloha/media/MpvPlayer.h"

#include <QDataStream>
#include <QFile>
#include <QGuiApplication>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QQuickGraphicsDevice>
#include <QQuickRenderControl>
#include <QQuickRenderTarget>
#include <QQuickWindow>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QtTest>

#ifdef ALOHA_WITH_MPV
#include <QOpenGLFramebufferObject>
#endif

using aloha::media::MpvPlayer;

namespace {

/// Half a second of silence, as a WAV file.
QByteArray wav()
{
    const quint32 rate = 8000;
    const QByteArray samples(static_cast<qsizetype>(rate), '\0');   // 16 bit mono
    QByteArray out;
    QDataStream s(&out, QIODevice::WriteOnly);
    s.setByteOrder(QDataStream::LittleEndian);
    s.writeRawData("RIFF", 4);
    s << quint32(36 + samples.size());
    s.writeRawData("WAVEfmt ", 8);
    s << quint32(16) << quint16(1) << quint16(1) << rate << quint32(rate * 2) << quint16(2)
      << quint16(16);
    s.writeRawData("data", 4);
    s << quint32(samples.size());
    s.writeRawData(samples.constData(), static_cast<int>(samples.size()));
    return out;
}

#ifdef ALOHA_WITH_MPV
/// Two seconds of plain red, 64 × 64, as uncompressed YUV4MPEG2.
QByteArray redVideo()
{
    QByteArray out("YUV4MPEG2 W64 H64 F10:1 Ip A1:1 C420jpeg\n");
    for (int frame = 0; frame < 20; ++frame) {
        out += "FRAME\n" + QByteArray(64 * 64, char(76)) + QByteArray(32 * 32, char(85))
             + QByteArray(32 * 32, char(255));
    }
    return out;
}
#endif

/// Answers GET with what it was given, and remembers what was asked for.
class Files : public QTcpServer {
public:
    QHash<QByteArray, QByteArray> content;
    QList<QByteArray> asked;

    Files()
    {
        listen(QHostAddress::LocalHost);
        connect(this, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket* socket = nextPendingConnection()) {
                connect(socket, &QTcpSocket::readyRead, socket, [this, socket] {
                    const QByteArray request = socket->readAll();
                    const QByteArray path = request.split(' ').value(1);
                    asked.append(path);
                    const QByteArray body = content.value(path);
                    socket->write(QByteArray(content.contains(path) ? "HTTP/1.1 200 OK\r\n"
                                                                    : "HTTP/1.1 404 Not Found\r\n")
                                  + (path.endsWith(".m3u8")
                                         ? "Content-Type: application/vnd.apple.mpegurl\r\n"
                                         : "Content-Type: audio/wav\r\n")
                                  + "Content-Length: " + QByteArray::number(body.size())
                                  + "\r\nConnection: close\r\n\r\n" + body);
                    socket->disconnectFromHost();
                });
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            }
        });
    }
    QUrl url(const QString& path) const
    {
        return QUrl(QStringLiteral("http://127.0.0.1:%1%2").arg(serverPort()).arg(path));
    }
};

QByteArray playlist(const QString& segment)
{
    return "#EXTM3U\n#EXT-X-VERSION:3\n#EXT-X-TARGETDURATION:1\n#EXTINF:0.5,\n"
         + segment.toUtf8() + "\n#EXT-X-ENDLIST\n";
}

}  // namespace

class MediaTest : public QObject {
    Q_OBJECT

private Q_SLOTS:
    void initTestCase() { qputenv("ALOHA_MPV_AO", "null"); }

    void onlyNetworkAddressesPlay_data()
    {
        QTest::addColumn<QString>("address");
        QTest::addColumn<bool>("remote");
        QTest::addColumn<bool>("local");
        QTest::newRow("https") << "https://cloud.example/media/1.mp4" << true << true;
        QTest::newRow("http") << "http://localhost:8080/a.mp4" << true << true;
        QTest::newRow("file") << "file:///etc/hosts" << false << true;
        QTest::newRow("no host") << "https:///a.mp4" << false << false;
        QTest::newRow("relative") << "a.mp4" << false << false;
        QTest::newRow("edl") << "edl://file:///etc/hosts" << false << false;
        QTest::newRow("lavf") << "lavf://file:/etc/hosts" << false << false;
        QTest::newRow("memory") << "memory://x" << false << false;
        QTest::newRow("device") << "av://v4l2:/dev/video0" << false << false;
        QTest::newRow("empty") << "" << false << false;
    }
    void onlyNetworkAddressesPlay()
    {
        QFETCH(QString, address);
        QTEST(MpvPlayer::mayPlay(QUrl(address), false), "remote");
        QTEST(MpvPlayer::mayPlay(QUrl(address), true), "local");
    }

    void aFileIsRefusedUnlessAskedFor()
    {
        QTemporaryDir dir;
        QFile file(dir.filePath(QStringLiteral("a.wav")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(wav());
        file.close();

        MpvPlayer player;
        player.setAudioOnly(true);
        QSignalSpy refused(&player, &MpvPlayer::errorOccurred);
        player.setSource(QUrl::fromLocalFile(file.fileName()));
        QTRY_COMPARE(refused.count(), 1);
        QVERIFY(!player.isReady());

        if (!MpvPlayer::isAvailable()) {
            return;
        }
        MpvPlayer gate;
        gate.setAudioOnly(true);
        gate.setLocalFiles(true);
        gate.setSource(QUrl::fromLocalFile(file.fileName()));
        QTRY_VERIFY(gate.isReady());
    }

    void aPlaylistCannotReachAFile()
    {
        if (!MpvPlayer::isAvailable()) {
            QSKIP("no libmpv in this build");
        }
        QTemporaryDir dir;
        QFile file(dir.filePath(QStringLiteral("private.wav")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(wav());
        file.close();

        Files server;
        server.content.insert("/good.m3u8", playlist(QStringLiteral("segment.wav")));
        server.content.insert("/segment.wav", wav());
        server.content.insert("/bad.m3u8",
                              playlist(QUrl::fromLocalFile(file.fileName()).toString()));

        MpvPlayer good;
        good.setAudioOnly(true);
        good.setSource(server.url(QStringLiteral("/good.m3u8")));
        QTRY_VERIFY(good.isReady());
        QVERIFY(server.asked.contains("/segment.wav"));

        MpvPlayer bad;
        bad.setAudioOnly(true);
        QSignalSpy failed(&bad, &MpvPlayer::errorOccurred);
        bad.setSource(server.url(QStringLiteral("/bad.m3u8")));
        QTRY_VERIFY(failed.count() > 0);
        QVERIFY(server.asked.contains("/bad.m3u8"));
        QVERIFY(!bad.isReady());
    }

    void theLibrariesSayWhatTheyAre()
    {
        const auto libraries = MpvPlayer::libraries();
        QCOMPARE(libraries.isEmpty(), !MpvPlayer::isAvailable());
        for (const auto& library : libraries) {
            QVERIFY(!library.version.isEmpty());
            QVERIFY(library.licence.contains(QLatin1String("GPL-")));
        }
    }

    void withoutLibmpvItSaysSo()
    {
        if (MpvPlayer::isAvailable()) {
            QSKIP("this build has libmpv");
        }
        MpvPlayer player;
        QSignalSpy refused(&player, &MpvPlayer::errorOccurred);
        player.setSource(QUrl(QStringLiteral("https://cloud.example/a.mp4")));
        QTRY_COMPARE(refused.count(), 1);
        QVERIFY(refused.at(0).at(0).toString().contains(QLatin1String("not available")));
        player.play();
        player.setVolume(30);
        QCOMPARE(player.volume(), 30);
        QVERIFY(!player.isPlaying());
    }

#ifdef ALOHA_WITH_MPV
    void itDrawsAndGoesAway_data()
    {
        QTest::addColumn<bool>("itemFirst");
        QTest::newRow("the item goes first, as in a closed viewer") << true;
        QTest::newRow("the scene goes first, as in a hidden window") << false;
    }
    /// libmpv aborts the whole process when its handle is destroyed under a
    /// render context, so getting to the end of this is the assertion.
    void itDrawsAndGoesAway()
    {
        QFETCH(bool, itemFirst);
        if (QGuiApplication::platformName() == QLatin1String("offscreen")) {
            QSKIP("the offscreen platform has no OpenGL");
        }
        QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
        QOpenGLContext gl;
        if (!gl.create()) {
            QSKIP("no OpenGL here");
        }
        QOffscreenSurface surface;
        surface.setFormat(gl.format());
        surface.create();
        if (!gl.makeCurrent(&surface)) {
            QSKIP("no OpenGL here");
        }
        QTemporaryDir dir;
        QFile file(dir.filePath(QStringLiteral("red.y4m")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(redVideo());
        file.close();

        auto control = std::make_unique<QQuickRenderControl>();
        auto window = std::make_unique<QQuickWindow>(control.get());
        window->setGraphicsDevice(QQuickGraphicsDevice::fromOpenGLContext(&gl));
        QVERIFY(control->initialize());
        auto target = std::make_unique<QOpenGLFramebufferObject>(
            QSize(64, 64), QOpenGLFramebufferObject::CombinedDepthStencil);
        window->setRenderTarget(QQuickRenderTarget::fromOpenGLTexture(target->texture(), QSize(64, 64)));
        window->resize(64, 64);
        window->contentItem()->setSize(QSizeF(64, 64));

        auto* player = new MpvPlayer(window->contentItem());
        player->setSize(QSizeF(64, 64));
        player->setLocalFiles(true);
        player->setLoop(true);
        player->setSource(QUrl::fromLocalFile(file.fileName()));
        player->play();

        const auto frame = [&] {
            control->polishItems();
            control->beginFrame();
            control->sync();
            control->render();
            control->endFrame();
            gl.makeCurrent(&surface);
            return target->toImage().pixelColor(32, 32);
        };
        QColor seen;
        const auto red = [&] {
            seen = frame();
            return seen.red() > 200 && seen.green() < 60 && seen.blue() < 60;
        };
        QVERIFY2(QTest::qWaitFor(red, 10000),
                 qPrintable(QStringLiteral("the video should be red, seen: ") + seen.name()));
        QCOMPARE(player->videoWidth(), 64);

        if (itemFirst) {
            delete player;
            QTest::qWait(50);
            frame();
        }
        gl.makeCurrent(&surface);
        target.reset();
        control->invalidate();
        window.reset();
        control.reset();
        QTest::qWait(50);
    }
#endif
};

QTEST_MAIN(MediaTest)
#include "tst_Media.moc"

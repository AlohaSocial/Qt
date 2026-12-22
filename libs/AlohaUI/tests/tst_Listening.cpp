// SPDX-License-Identifier: GPL-3.0-or-later
// The mini-player's speed and sleep timer.
#include "aloha/ui/MediaSession.h"

#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

using namespace aloha::ui;

namespace {
class FakeNowPlaying : public aloha::platform::NowPlayingService {
public:
    void clear() override {}
    void update(const aloha::platform::NowPlaying& n) override { now = n; }
    [[nodiscard]] bool available() const override { return true; }
    aloha::platform::NowPlaying now;
};
}  // namespace

class ListeningTest : public QObject {
    Q_OBJECT
    QTemporaryDir dir_;

private Q_SLOTS:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("AlohaTests"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_AlohaListening"));
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir_.path());
    }

    void theSpeedIsRememberedAndTold()
    {
        {
            MediaSession media;
            QCOMPARE(media.speed(), 1.0);
            media.setSpeed(1.5);
        }
        MediaSession media;
        QCOMPARE(media.speed(), 1.5);
        FakeNowPlaying system;
        media.setService(&system);
        media.update(QStringLiteral("Episode"), {}, {}, 60, 1, true);
        QCOMPARE(system.now.rate, 1.5);
        media.setSpeed(7);   // not one the menu can show
        QCOMPARE(media.speed(), 1.0);
        QSettings().setValue(QStringLiteral("media/audioSpeed"), 0);
        QCOMPARE(MediaSession().speed(), 1.0);
    }

    void aTimedStopFadesThenPauses()
    {
        QDateTime now(QDate(2026, 12, 22), QTime(23, 0), QTimeZone::UTC);
        SleepTimer timer;
        timer.setClock([&now] { return now; });
        QSignalSpy expired(&timer, &SleepTimer::expired);
        timer.choose(15);
        QCOMPARE(timer.minutesLeft(), 15);
        now = now.addSecs(14 * 60 + 1);
        timer.tick();
        QCOMPARE(timer.minutesLeft(), 1);
        QCOMPARE(timer.fade(), 1.0);
        now = now.addSecs(54);
        timer.tick();
        QCOMPARE(timer.fade(), 0.5);
        // Another one plays on until then: time is not the end of a track.
        QVERIFY(timer.carriesOn());
        // The computer slept over the end.
        now = now.addSecs(3600);
        timer.tick();
        QCOMPARE(expired.count(), 1);
        QCOMPARE(timer.choice(), 0);
        QCOMPARE(timer.fade(), 1.0);
        timer.tick();
        QCOMPARE(expired.count(), 1);
    }

    void theEndOfTheTrackIsAskedForOnce()
    {
        SleepTimer timer;
        QVERIFY(timer.carriesOn());
        timer.choose(SleepTimer::EndOfTrack);
        QCOMPARE(timer.minutesLeft(), 0);
        QVERIFY(!timer.carriesOn());
        QCOMPARE(timer.choice(), 0);
        QVERIFY(timer.carriesOn());
        timer.choose(30);
        timer.cancel();
        QCOMPARE(timer.minutesLeft(), 0);
    }
};

QTEST_GUILESS_MAIN(ListeningTest)
#include "tst_Listening.moc"

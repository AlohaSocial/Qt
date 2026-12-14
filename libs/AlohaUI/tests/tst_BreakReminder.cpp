// SPDX-License-Identifier: GPL-3.0-or-later
// 05 §12 — the break reminder's clock, against the shared wellbeing contract:
// pause while hidden, reset after a 10-minute break, limit 0 = off, the
// default of 30, a fresh count after dismissing, and survival across a
// relaunch. The clock is fake and advanced a minute at a time, as the real
// checkpoint timer would; nothing here sleeps.

#include <QTest>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>

#include "aloha/ui/BreakReminderClock.h"

using namespace aloha::ui;

namespace {

constexpr qint64 kMinute = 60LL * 1000;

}  // namespace

class TestBreakReminder : public QObject {
    Q_OBJECT

private:
    QTemporaryDir dir_;
    std::unique_ptr<QSettings> store_;
    qint64 now_ = 0;

    [[nodiscard]] std::unique_ptr<BreakReminderClock> makeClock()
    {
        return std::make_unique<BreakReminderClock>(store_.get(),
                                                    [this] { return now_; });
    }

    /// A signed-in account showing in a window that is in front.
    [[nodiscard]] std::unique_ptr<BreakReminderClock> makeRunningClock(int limit = 30)
    {
        auto clock = makeClock();
        clock->setLimitMinutes(limit);
        clock->setSignedIn(true);
        clock->setForeground(true);
        return clock;
    }

    /// Moves the fake clock on a minute at a time, ticking as the clock's own
    /// checkpoint timer would.
    void advance(BreakReminderClock& clock, int minutes)
    {
        for (int i = 0; i < minutes; ++i) {
            now_ += kMinute;
            clock.tick();
        }
    }

    /// Time passing with nothing ticking — the app is away, so its timer is
    /// stopped.
    void elapse(int minutes) { now_ += minutes * kMinute; }

private slots:
    void init()
    {
        QVERIFY(dir_.isValid());
        store_ = std::make_unique<QSettings>(dir_.filePath(QStringLiteral("clock.ini")),
                                             QSettings::IniFormat);
        store_->clear();
        now_ = 1'800'000'000'000LL;   // an arbitrary wall-clock moment
    }

    void cleanup() { store_.reset(); }

    void theDefaultLimitIsThirtyMinutes()
    {
        const auto clock = makeClock();
        QCOMPARE(clock->limitMinutes(), 30);
        QVERIFY(clock->enabled());
    }

    void remindsAtTheLimitAndNotBefore()
    {
        auto clock = makeRunningClock(30);
        QSignalSpy spy(clock.get(), &BreakReminderClock::showingChanged);
        advance(*clock, 29);
        QVERIFY(!clock->showing());
        QVERIFY(clock->counting());
        advance(*clock, 1);
        QVERIFY(clock->showing());
        QCOMPARE(spy.count(), 1);
    }

    void theCountIsPausedWhileTheReminderShows()
    {
        auto clock = makeRunningClock(30);
        advance(*clock, 30);
        QVERIFY(clock->showing());
        QVERIFY(!clock->counting());
        advance(*clock, 20);
        QCOMPARE(clock->elapsedSeconds(), 30 * 60);
        QVERIFY(clock->showing());
    }

    void timeInTheBackgroundDoesNotCount()
    {
        auto clock = makeRunningClock(30);
        advance(*clock, 20);
        clock->setForeground(false);
        QVERIFY(!clock->counting());
        elapse(9);   // away, but not long enough to be a break
        clock->setForeground(true);
        QCOMPARE(clock->elapsedSeconds(), 20 * 60);
        advance(*clock, 9);
        QVERIFY(!clock->showing());
        advance(*clock, 1);
        QVERIFY(clock->showing());
    }

    void aMinimisedWindowDoesNotCount()
    {
        auto clock = makeRunningClock(30);
        advance(*clock, 10);
        // The app can stay active on macOS with its only window in the Dock.
        clock->setWindowVisible(false);
        QVERIFY(!clock->counting());
        elapse(5);
        clock->setWindowVisible(true);
        QCOMPARE(clock->elapsedSeconds(), 10 * 60);
    }

    void aTenMinuteBreakStartsTheCountAgain()
    {
        auto clock = makeRunningClock(30);
        advance(*clock, 25);
        clock->setForeground(false);
        elapse(10);
        clock->setForeground(true);
        QCOMPARE(clock->elapsedSeconds(), 0);
        advance(*clock, 29);
        QVERIFY(!clock->showing());
        advance(*clock, 1);
        QVERIFY(clock->showing());
    }

    void aBreakWhileTheReminderShowsClearsIt()
    {
        auto clock = makeRunningClock(30);
        advance(*clock, 30);
        QVERIFY(clock->showing());
        clock->setForeground(false);
        elapse(12);
        clock->setForeground(true);
        // They took the break the reminder suggested.
        QVERIFY(!clock->showing());
        QCOMPARE(clock->elapsedSeconds(), 0);
    }

    void sleepingWithTheAppInFrontIsABreak()
    {
        // A laptop lid closed on the app never reports it inactive; the
        // timer just fires late. That gap must not count as scrolling.
        auto clock = makeRunningClock(30);
        advance(*clock, 20);
        elapse(45);
        clock->tick();
        QVERIFY(!clock->showing());
        QCOMPARE(clock->elapsedSeconds(), 0);
        QVERIFY(clock->counting());
    }

    void zeroTurnsTheReminderOff()
    {
        auto clock = makeRunningClock(0);
        QVERIFY(!clock->enabled());
        advance(*clock, 180);
        QVERIFY(!clock->showing());
        QVERIFY(!clock->counting());
    }

    void aNegativeLimitIsOffToo()
    {
        auto clock = makeRunningClock(-5);
        QCOMPARE(clock->limitMinutes(), 0);
        QVERIFY(!clock->enabled());
        advance(*clock, 60);
        QVERIFY(!clock->showing());
    }

    void turningItOffHidesAShowingReminder()
    {
        auto clock = makeRunningClock(30);
        advance(*clock, 30);
        QVERIFY(clock->showing());
        clock->setLimitMinutes(0);
        QVERIFY(!clock->showing());
    }

    void dismissingStartsAFreshCount()
    {
        auto clock = makeRunningClock(30);
        advance(*clock, 30);
        QVERIFY(clock->showing());
        clock->dismiss();
        QVERIFY(!clock->showing());
        QVERIFY(clock->counting());
        QCOMPARE(clock->elapsedSeconds(), 0);
        // The next one comes after another full limit, not sooner.
        advance(*clock, 29);
        QVERIFY(!clock->showing());
        advance(*clock, 1);
        QVERIFY(clock->showing());
    }

    void nothingCountsWithoutASignedInAccount()
    {
        auto clock = makeClock();
        clock->setForeground(true);
        advance(*clock, 45);
        QVERIFY(!clock->counting());
        QVERIFY(!clock->showing());
        QCOMPARE(clock->elapsedSeconds(), 0);
    }

    void signingOutHidesItAndStopsTheCount()
    {
        auto clock = makeRunningClock(30);
        advance(*clock, 30);
        QVERIFY(clock->showing());
        clock->setSignedIn(false);
        QVERIFY(!clock->showing());
        QVERIFY(!clock->counting());
    }

    void aHeldReminderWaitsRatherThanBeingLost()
    {
        auto clock = makeRunningClock(30);
        // The composer is open: the reminder must not appear over a draft.
        clock->setHeld(true);
        advance(*clock, 31);
        QVERIFY(!clock->showing());
        QVERIFY(!clock->counting());
        clock->setHeld(false);
        QVERIFY(clock->showing());
    }

    void aLowerLimitAlreadyPassedShowsItAtOnce()
    {
        // The person picks a shorter length in Settings, or switches to an
        // account that has one.
        auto clock = makeRunningClock(30);
        advance(*clock, 20);
        clock->setLimitMinutes(15);
        QVERIFY(clock->showing());
        // And a longer one lifts it again, without losing the count.
        clock->setLimitMinutes(60);
        QVERIFY(!clock->showing());
        QVERIFY(clock->counting());
        QCOMPARE(clock->elapsedSeconds(), 20 * 60);
    }

    void changingTheLimitKeepsWhatWasCounted()
    {
        auto clock = makeRunningClock(30);
        advance(*clock, 20);
        clock->setLimitMinutes(45);
        QCOMPARE(clock->elapsedSeconds(), 20 * 60);
        advance(*clock, 24);
        QVERIFY(!clock->showing());
        advance(*clock, 1);
        QVERIFY(clock->showing());
    }

    void theCountSurvivesARelaunchWithinTenMinutes()
    {
        {
            auto clock = makeRunningClock(30);
            advance(*clock, 20);
        }   // quit
        QCOMPARE(store_->value(QLatin1StringView(BreakReminderClock::kAccumulatedKey))
                     .toLongLong(),
                 20 * 60);
        elapse(5);
        auto clock = makeRunningClock(30);
        QCOMPARE(clock->elapsedSeconds(), 20 * 60);
        advance(*clock, 10);
        QVERIFY(clock->showing());
    }

    void aRelaunchAfterABreakStartsAgain()
    {
        {
            auto clock = makeRunningClock(30);
            advance(*clock, 20);
        }
        elapse(10);
        auto clock = makeRunningClock(30);
        QCOMPARE(clock->elapsedSeconds(), 0);
    }

    void theCountIsCheckpointedWhileItRuns()
    {
        // A crash must not lose more than a minute of the count.
        auto clock = makeRunningClock(30);
        advance(*clock, 7);
        QCOMPARE(store_->value(QLatin1StringView(BreakReminderClock::kAccumulatedKey))
                     .toLongLong(),
                 7 * 60);
        QCOMPARE(store_->value(QLatin1StringView(BreakReminderClock::kLastForegroundKey))
                     .toLongLong(),
                 now_);
    }

    void aReminderDueAtQuitShowsAgainOnARelaunch()
    {
        {
            auto clock = makeRunningClock(30);
            advance(*clock, 30);
            QVERIFY(clock->showing());
        }
        elapse(2);
        auto clock = makeRunningClock(30);
        QVERIFY(clock->showing());
    }
};

QTEST_GUILESS_MAIN(TestBreakReminder)
#include "tst_BreakReminder.moc"

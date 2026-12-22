// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// G22 — the mini-player's sleep timer: off, a number of minutes, or the end
// of the track. A timed one fades the sound out over its last ten seconds and
// pauses, so what was playing can be picked up where the listener drifted
// off. The clock is the wall's: time the computer slept counts.

#include <QDateTime>
#include <QObject>
#include <QTimer>

#include <functional>

namespace aloha::ui {

class SleepTimer : public QObject {
    Q_OBJECT
    /// Minutes chosen, 0 for off, EndOfTrack for the end of this one.
    Q_PROPERTY(int choice READ choice NOTIFY changed)
    /// Whole minutes left, rounded up; 0 while no time is running.
    Q_PROPERTY(int minutesLeft READ minutesLeft NOTIFY changed)
    /// 1, falling to 0 over the last seconds: what the volume is times.
    Q_PROPERTY(double fade READ fade NOTIFY fadeChanged)

public:
    static constexpr int EndOfTrack = -1;
    static constexpr int kFadeMs = 10000;

    explicit SleepTimer(QObject* parent = nullptr);

    [[nodiscard]] int choice() const { return choice_; }
    [[nodiscard]] int minutesLeft() const;
    [[nodiscard]] double fade() const { return fade_; }

    /// Choosing the same number again starts the count again.
    Q_INVOKABLE void choose(int minutesOrEnd);
    Q_INVOKABLE void cancel() { choose(0); }
    /// A track ended: false when the timer asked to stop there (and is then
    /// used up), true when the next one may play.
    Q_INVOKABLE bool carriesOn();

    /// Looks at the clock; the timer inside calls it, tests do too.
    void tick();
    void setClock(std::function<QDateTime()>);

Q_SIGNALS:
    void changed();
    void fadeChanged();
    /// Time to pause.
    void expired();

private:
    void setFade(double);

    int choice_ = 0;
    int shownMinutes_ = 0;
    double fade_ = 1;
    QDateTime deadline_;
    std::function<QDateTime()> clock_;
    QTimer ticker_;
};

}  // namespace aloha::ui

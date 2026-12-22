// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/SleepTimer.h"

#include <algorithm>

namespace aloha::ui {

SleepTimer::SleepTimer(QObject* parent)
    : QObject(parent), clock_([] { return QDateTime::currentDateTimeUtc(); })
{
    connect(&ticker_, &QTimer::timeout, this, &SleepTimer::tick);
}

void SleepTimer::setClock(std::function<QDateTime()> clock)
{
    clock_ = std::move(clock);
}

int SleepTimer::minutesLeft() const
{
    if (!deadline_.isValid()) {
        return 0;
    }
    const qint64 left = std::max<qint64>(0, clock_().msecsTo(deadline_));
    return static_cast<int>((left + 59999) / 60000);
}

void SleepTimer::choose(int minutesOrEnd)
{
    choice_ = minutesOrEnd == EndOfTrack ? EndOfTrack : std::max(0, minutesOrEnd);
    deadline_ = choice_ > 0 ? clock_().addSecs(choice_ * 60) : QDateTime();
    if (deadline_.isValid()) {
        ticker_.start(1000);
    } else {
        ticker_.stop();
    }
    shownMinutes_ = minutesLeft();
    setFade(1);
    Q_EMIT changed();
}

bool SleepTimer::carriesOn()
{
    if (choice_ != EndOfTrack) {
        return true;
    }
    choose(0);
    return false;
}

void SleepTimer::tick()
{
    if (!deadline_.isValid()) {
        return;
    }
    const qint64 left = clock_().msecsTo(deadline_);
    if (left <= 0) {
        // Paused first, so the volume does not come back into the sound.
        ticker_.stop();
        Q_EMIT expired();
        choose(0);
        return;
    }
    if (left <= kFadeMs) {
        ticker_.setInterval(250);
        setFade(static_cast<double>(left) / kFadeMs);
    } else {
        // The next whole second, but not past the start of the fade.
        ticker_.setInterval(static_cast<int>(std::min<qint64>(1000, left - kFadeMs)));
    }
    if (const int minutes = minutesLeft(); minutes != shownMinutes_) {
        shownMinutes_ = minutes;
        Q_EMIT changed();
    }
}

void SleepTimer::setFade(double fade)
{
    if (!qFuzzyCompare(1 + fade_, 1 + fade)) {
        fade_ = fade;
        Q_EMIT fadeChanged();
    }
}

}  // namespace aloha::ui

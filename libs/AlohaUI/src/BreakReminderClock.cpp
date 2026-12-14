// SPDX-License-Identifier: MIT
#include "aloha/ui/BreakReminderClock.h"

#include "aloha/models/Instance.h"

#include <QDateTime>
#include <QGuiApplication>
#include <QSettings>

#include <algorithm>

namespace aloha::ui {

BreakReminderClock::BreakReminderClock(QObject* parent)
    : BreakReminderClock(nullptr, {}, parent)
{
}

BreakReminderClock::BreakReminderClock(QSettings* store, TimeSource now,
                                       QObject* parent)
    : QObject(parent), store_(store), now_(std::move(now)),
      limitMinutes_(models::kDefaultBreakReminderMinutes)
{
    if (store_ == nullptr) {
        ownedStore_ = std::make_unique<QSettings>();
        store_ = ownedStore_.get();
    }
    if (!now_) {
        now_ = [] { return QDateTime::currentMSecsSinceEpoch(); };
    }
    // To the second is plenty for a reminder measured in minutes, and lets
    // the OS coalesce the wake-up with others.
    timer_.setTimerType(Qt::VeryCoarseTimer);
    timer_.setSingleShot(true);
    connect(&timer_, &QTimer::timeout, this, &BreakReminderClock::tick);
    load();
}

BreakReminderClock::~BreakReminderClock()
{
    // Quitting is not a break: what was counted, and the moment the app was
    // last in front, are written down so a relaunch within ten minutes
    // carries on from here.
    const qint64 now = now_();
    foldSpan(now);
    if (wasVisible_) {
        lastForegroundAt_ = now;
    }
    persist(now);
}

void BreakReminderClock::followApplicationState(QGuiApplication* app)
{
    if (app == nullptr) {
        return;
    }
    connect(app, &QGuiApplication::applicationStateChanged, this,
            [this](Qt::ApplicationState state) {
                setForeground(state == Qt::ApplicationActive);
            });
    setForeground(QGuiApplication::applicationState() == Qt::ApplicationActive);
}

void BreakReminderClock::setForeground(bool foreground)
{
    if (foreground_ == foreground) {
        return;
    }
    foreground_ = foreground;
    tick();
}

void BreakReminderClock::setSignedIn(bool signedIn)
{
    if (signedIn_ == signedIn) {
        return;
    }
    signedIn_ = signedIn;
    tick();
}

void BreakReminderClock::setLimitMinutes(int minutes)
{
    minutes = std::max(minutes, 0);
    if (limitMinutes_ == minutes) {
        return;
    }
    limitMinutes_ = minutes;
    Q_EMIT limitChanged();
    tick();
}

void BreakReminderClock::setWindowVisible(bool visible)
{
    if (windowVisible_ == visible) {
        return;
    }
    windowVisible_ = visible;
    Q_EMIT inputsChanged();
    tick();
}

void BreakReminderClock::setHeld(bool held)
{
    if (held_ == held) {
        return;
    }
    held_ = held;
    Q_EMIT inputsChanged();
    tick();
}

qint64 BreakReminderClock::elapsedSeconds() const
{
    return elapsedMsAt(now_()) / 1000;
}

void BreakReminderClock::dismiss()
{
    startAfresh();
    tick();
}

void BreakReminderClock::tick()
{
    const qint64 now = now_();
    const bool visible = foreground_ && windowVisible_;

    if (visible && !wasVisible_) {
        // Back in front. Away for a whole break in one go — including across
        // a relaunch — and the stretch is over.
        if (lastForegroundAt_ > 0 && now - lastForegroundAt_ >= kBreakMs) {
            startAfresh();
        }
    } else if (!visible && wasVisible_) {
        lastForegroundAt_ = now;
    }
    wasVisible_ = visible;

    // A machine that sleeps with the app in front never reports it inactive,
    // and its timers simply fire late. A gap of a whole break between two
    // ticks is a break, not ten minutes of scrolling.
    if (spanStart_ && lastTick_ > 0 && now - lastTick_ >= kBreakMs) {
        startAfresh();
    }

    // At the limit the stretch is folded in and the count stops: while the
    // reminder is due or showing, nothing more is added.
    if (spanStart_ && enabled() && elapsedMsAt(now) >= limitMs()) {
        foldSpan(now);
    }
    const bool due = enabled() && accumulatedMs_ >= limitMs();
    const bool shouldCount = visible && signedIn_ && enabled() && !due;

    if (!shouldCount) {
        foldSpan(now);
    } else if (!spanStart_) {
        spanStart_ = now;
    }
    lastTick_ = spanStart_ ? now : 0;

    persist(now);
    schedule(now);

    // Never during sign-in or with nobody signed in; never over something
    // that is held open. A due reminder waits for those rather than being
    // lost.
    const bool show = due && signedIn_ && !held_;
    if (show != showing_) {
        showing_ = show;
        Q_EMIT showingChanged();
    }
}

void BreakReminderClock::load()
{
    accumulatedMs_ = std::max<qint64>(
        store_->value(QLatin1StringView(kAccumulatedKey), 0).toLongLong(), 0) * 1000;
    lastForegroundAt_ =
        store_->value(QLatin1StringView(kLastForegroundKey), 0).toLongLong();
}

void BreakReminderClock::persist(qint64 now)
{
    store_->setValue(QLatin1StringView(kAccumulatedKey), elapsedMsAt(now) / 1000);
    // While in front, "last in the foreground" is now; once away, it is the
    // moment the app left.
    store_->setValue(QLatin1StringView(kLastForegroundKey),
                     wasVisible_ ? now : lastForegroundAt_);
}

void BreakReminderClock::foldSpan(qint64 until)
{
    if (!spanStart_) {
        return;
    }
    // A wall clock set backwards must not subtract from the count.
    accumulatedMs_ += std::max<qint64>(until - *spanStart_, 0);
    spanStart_.reset();
}

void BreakReminderClock::startAfresh()
{
    accumulatedMs_ = 0;
    spanStart_.reset();
    lastTick_ = 0;
}

void BreakReminderClock::schedule(qint64 now)
{
    if (!spanStart_) {
        timer_.stop();
        return;
    }
    const qint64 remaining = std::max<qint64>(limitMs() - elapsedMsAt(now), 0);
    timer_.start(static_cast<int>(std::min(remaining, kCheckpointMs)));
}

qint64 BreakReminderClock::limitMs() const
{
    return static_cast<qint64>(limitMinutes_) * 60 * 1000;
}

qint64 BreakReminderClock::elapsedMsAt(qint64 now) const
{
    return accumulatedMs_
         + (spanStart_ ? std::max<qint64>(now - *spanStart_, 0) : 0);
}

}  // namespace aloha::ui

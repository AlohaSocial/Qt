// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/ui/MinuteClock.h"

#include <QGuiApplication>
#include <QPointer>
#include <QWindow>

namespace aloha::ui {

MinuteClock* MinuteClock::instance()
{
    static QPointer<MinuteClock> clock;
    if (clock == nullptr) {
        clock = new MinuteClock(QCoreApplication::instance());
    }
    return clock;
}

MinuteClock::MinuteClock(QObject* parent) : QObject(parent)
{
    timer_.setInterval(60 * 1000);
    timer_.setTimerType(Qt::VeryCoarseTimer);
    connect(&timer_, &QTimer::timeout, this, &MinuteClock::tick);
    timer_.start();
    if (auto* gui = qobject_cast<QGuiApplication*>(QCoreApplication::instance())) {
        connect(gui, &QGuiApplication::applicationStateChanged, this,
                [this](Qt::ApplicationState state) {
                    if (state == Qt::ApplicationActive && owed_) {
                        tick();
                    }
                });
    }
}

bool MinuteClock::anyWindowVisible()
{
    if (qobject_cast<QGuiApplication*>(QCoreApplication::instance()) == nullptr) {
        return true;
    }
    const QWindowList windows = QGuiApplication::topLevelWindows();
    for (const QWindow* window : windows) {
        if (window->isVisible() && !(window->windowStates() & Qt::WindowMinimized)) {
            return true;
        }
    }
    return windows.isEmpty();
}

void MinuteClock::tick()
{
    owed_ = !anyWindowVisible();
    if (!owed_) {
        Q_EMIT minute();
    }
}

}  // namespace aloha::ui

// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// "2m" is only true for a minute. One timer for every list in the app says
// when the relative times want reading again, and it is silent while no
// window shows them.

#include <QObject>
#include <QTimer>

namespace aloha::ui {

class MinuteClock : public QObject {
    Q_OBJECT

public:
    /// The one clock, created on first use and owned by the application.
    static MinuteClock* instance();

    /// Whether the person could be looking at any window: one is shown and
    /// not minimised. True where there are no windows at all (a test).
    [[nodiscard]] static bool anyWindowVisible();

Q_SIGNALS:
    void minute();

private:
    explicit MinuteClock(QObject* parent);
    void tick();

    QTimer timer_;
    /// A minute passed while nothing was visible: told on return.
    bool owed_ = false;
};

}  // namespace aloha::ui

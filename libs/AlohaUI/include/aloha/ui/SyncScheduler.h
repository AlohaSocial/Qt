// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 08 §3 — when to ask the server for news. One place decides the interval
// (streaming, hidden windows and power saving stretch it), notices that the
// computer slept, and that the network came back.

#include <QObject>
#include <QTimer>

#include <functional>

namespace aloha::ui {

class SyncScheduler : public QObject {
    Q_OBJECT

public:
    explicit SyncScheduler(QObject* parent = nullptr);

    void start();
    void stop();
    [[nodiscard]] bool running() const { return running_; }

    /// The person's choice, in seconds.
    void setInterval(int seconds);
    /// While the stream brings the news, asking is only the safety net for
    /// a connection that died unnoticed.
    void setStreaming(bool streaming);

    /// The interval as things stand now.
    [[nodiscard]] int effectiveInterval() const;

    /// What the scheduler goes by; replaced in tests.
    struct Surroundings {
        std::function<qint64()> now;          // seconds
        std::function<bool()>   visible;
        std::function<bool()>   savingPower;
    };
    void setSurroundings(Surroundings);
    /// Looks at the clock; runs by itself every few seconds.
    void look();

    static constexpr int kStreamingInterval = 300;

Q_SIGNALS:
    /// Time to ask for news.
    void due();
    /// The computer woke up or the network is back: whatever was under way
    /// is lost, and there may be news from the time in between.
    void resumed();

private:
    void watchNetwork();

    QTimer timer_;
    Surroundings around_;
    int  interval_ = 90;
    bool streaming_ = false;
    bool running_ = false;
    bool networkWatched_ = false;
    bool wasOffline_ = false;
    qint64 lastLook_ = 0;
    qint64 lastDue_ = 0;
};

}  // namespace aloha::ui

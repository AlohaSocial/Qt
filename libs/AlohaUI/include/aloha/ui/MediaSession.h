// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// G22, G112 — the one thing playing sound: the window's audio player tells
// it what is playing; it tells the system (Now Playing, MPRIS) and passes
// the system's media keys back as signals the window acts on.

#include "aloha/platform/NowPlayingService.h"
#include "aloha/ui/SleepTimer.h"

#include <QObject>
#include <QVariantList>

namespace aloha::ui {

class MediaSession : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool systemControls READ systemControls NOTIFY serviceChanged)
    /// How fast tracks play, this one and every later one; remembered.
    Q_PROPERTY(double speed READ speed WRITE setSpeed NOTIFY speedChanged)
    Q_PROPERTY(QVariantList speeds READ speeds CONSTANT)
    Q_PROPERTY(SleepTimer* sleepTimer READ sleepTimer CONSTANT)

public:
    explicit MediaSession(QObject* parent = nullptr);
    /// main.cpp hands over the platform's service; tests and the harness
    /// leave it unset.
    void setService(platform::NowPlayingService*);
    [[nodiscard]] bool systemControls() const { return service_ != nullptr && service_->available(); }

    [[nodiscard]] double speed() const { return speed_; }
    /// One of speeds(); anything else is normal speed.
    void setSpeed(double);
    [[nodiscard]] static QVariantList speeds();
    [[nodiscard]] SleepTimer* sleepTimer() { return &sleepTimer_; }

    Q_INVOKABLE void update(const QString& title, const QString& artist, const QUrl& artwork,
                            double duration, double position, bool playing);
    Q_INVOKABLE void clear();

Q_SIGNALS:
    void serviceChanged();
    void speedChanged();
    void playRequested();
    void pauseRequested();
    void toggleRequested();
    void nextRequested();
    void previousRequested();
    void stopRequested();

private:
    platform::NowPlayingService* service_ = nullptr;
    SleepTimer sleepTimer_;
    double speed_ = 1;
};

}  // namespace aloha::ui

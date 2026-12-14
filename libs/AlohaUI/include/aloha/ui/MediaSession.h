// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// G22, G112 — the one thing playing sound: the window's audio player tells
// it what is playing; it tells the system (Now Playing, MPRIS) and passes
// the system's media keys back as signals the window acts on.

#include "aloha/platform/NowPlayingService.h"

#include <QObject>

namespace aloha::ui {

class MediaSession : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool systemControls READ systemControls NOTIFY serviceChanged)

public:
    explicit MediaSession(QObject* parent = nullptr);
    /// main.cpp hands over the platform's service; tests and the harness
    /// leave it unset.
    void setService(platform::NowPlayingService*);
    [[nodiscard]] bool systemControls() const { return service_ != nullptr && service_->available(); }

    Q_INVOKABLE void update(const QString& title, const QString& artist, const QUrl& artwork,
                            double duration, double position, bool playing);
    Q_INVOKABLE void clear();

Q_SIGNALS:
    void serviceChanged();
    void playRequested();
    void pauseRequested();
    void toggleRequested();
    void nextRequested();
    void previousRequested();
    void stopRequested();

private:
    platform::NowPlayingService* service_ = nullptr;
};

}  // namespace aloha::ui

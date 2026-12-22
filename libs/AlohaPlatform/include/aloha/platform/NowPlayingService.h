// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 09 §6, G112 — what is playing, told to the system (the macOS Now Playing
// widget and media keys, MPRIS on Linux), and the system's play / pause /
// next / previous coming back. Windows' SystemMediaTransportControls need
// WinRT and are not written: the null service there, as everywhere a
// platform has none.

#include <QObject>
#include <QString>
#include <QUrl>

#include <memory>

namespace aloha::platform {

struct NowPlaying {
    QString title;
    QString artist;
    QUrl artwork;
    double duration = 0;
    double position = 0;
    bool playing = false;
};

class NowPlayingService : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    /// Nothing playing: the system shows nothing of the app.
    virtual void clear() = 0;
    virtual void update(const NowPlaying&) = 0;
    [[nodiscard]] virtual bool available() const = 0;

    [[nodiscard]] static std::unique_ptr<NowPlayingService> create();

Q_SIGNALS:
    void playRequested();
    void pauseRequested();
    void toggleRequested();
    void nextRequested();
    void previousRequested();
    void stopRequested();
    /// Linux: the media applet asked for the app's window.
    void raiseRequested();
};

}  // namespace aloha::platform

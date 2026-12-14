// SPDX-License-Identifier: MIT
#pragma once

// 01 §3 / 06 §3 — one mpv_handle and one mpv_render_context behind a Qt Quick
// item, so QML composites over hardware-decoded video rather than sitting
// beside it. 01 §8 forces the OpenGL RHI backend for exactly this.

#include <QQuickFramebufferObject>
#include <QUrl>

struct mpv_handle;
struct mpv_render_context;

namespace aloha::media {

class MpvPlayer : public QQuickFramebufferObject {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QUrl source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(bool playing READ isPlaying NOTIFY playingChanged)
    Q_PROPERTY(bool muted READ isMuted WRITE setMuted NOTIFY mutedChanged)
    Q_PROPERTY(bool loop READ loop WRITE setLoop NOTIFY loopChanged)
    Q_PROPERTY(double position READ position NOTIFY positionChanged)
    Q_PROPERTY(double duration READ duration NOTIFY durationChanged)
    Q_PROPERTY(int videoWidth READ videoWidth NOTIFY videoGeometryChanged)
    Q_PROPERTY(int videoHeight READ videoHeight NOTIFY videoGeometryChanged)
    Q_PROPERTY(bool ready READ isReady NOTIFY readyChanged)

public:
    explicit MpvPlayer(QQuickItem* parent = nullptr);
    ~MpvPlayer() override;

    [[nodiscard]] Renderer* createRenderer() const override;

    [[nodiscard]] QUrl source() const { return source_; }
    void setSource(const QUrl&);
    [[nodiscard]] bool isPlaying() const { return playing_; }
    [[nodiscard]] bool isMuted() const { return muted_; }
    void setMuted(bool);
    [[nodiscard]] bool loop() const { return loop_; }
    void setLoop(bool);
    [[nodiscard]] double position() const { return position_; }
    [[nodiscard]] double duration() const { return duration_; }
    [[nodiscard]] int videoWidth() const { return videoWidth_; }
    [[nodiscard]] int videoHeight() const { return videoHeight_; }
    [[nodiscard]] bool isReady() const { return ready_; }

    Q_INVOKABLE void play();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void togglePlay();
    Q_INVOKABLE void seek(double seconds);
    Q_INVOKABLE void stop();

    /// 06 §3 — the host allowlist. libmpv is told to refuse anything that is
    /// not the account's own instance, so a federated PeerTube video cannot
    /// reach its origin host however the playlist is written.
    void setAllowedHost(const QString& host);
    [[nodiscard]] QString allowedHost() const { return allowedHost_; }

    /// True when this build has libmpv at all. The video modes degrade to a
    /// poster and an explanation when it does not — 01 §7's null-service rule.
    [[nodiscard]] static bool isAvailable();

    [[nodiscard]] mpv_handle* handle() const { return mpv_; }

Q_SIGNALS:
    void sourceChanged();
    void playingChanged();
    void mutedChanged();
    void loopChanged();
    void positionChanged();
    void durationChanged();
    void videoGeometryChanged();
    void readyChanged();
    void endOfFile();
    void errorOccurred(const QString& message);

private:
    friend class MpvRenderer;

    void handleMpvEvents();
    /// Called from the render thread once mpv_render_context_create has
    /// succeeded. Until then vo=libmpv has nowhere to draw, and a loadfile
    /// issued earlier makes mpv decide the file has no usable video output
    /// and play it as audio only.
    void onRenderContextReady();
    void loadPending();
    void observe(const char* property, int format);

    mpv_handle* mpv_ = nullptr;
    QUrl    source_;
    QString allowedHost_;
    bool   playing_ = false;
    bool   muted_   = true;   // 06 §4 — audio never starts unmuted
    bool   loop_    = false;
    bool   ready_   = false;
    bool   renderReady_ = false;
    QUrl   pendingSource_;
    double position_ = 0.0;
    double duration_ = 0.0;
    int videoWidth_  = 0;
    int videoHeight_ = 0;
};

}  // namespace aloha::media

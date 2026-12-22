// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 01 §3 / 06 §3 — one mpv_handle and one mpv_render_context behind a Qt Quick
// item, so QML composites over hardware-decoded video rather than sitting
// beside it. 01 §8 forces the OpenGL RHI backend for exactly this.
//
// Built without libmpv (ALOHA_WITH_MPV=OFF) the type is still there, with the
// same properties and calls, so the QML is the same: it shows "Video is not
// available in this build." where the picture would be, and says the same
// through errorOccurred() when something is asked to play.

#include <QUrl>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

#ifdef ALOHA_WITH_MPV
#include <QQuickFramebufferObject>
#else
#include <QQuickPaintedItem>
#endif

#include <memory>

struct mpv_handle;

namespace aloha::media {

/// What is known about the video libraries in use, for the licence notice.
struct MediaLibrary {
    QString name;
    QString version;
    /// SPDX. What the loaded build is, not what the project could be built as.
    QString licence;
};

#ifdef ALOHA_WITH_MPV
using MpvPlayerBase = QQuickFramebufferObject;
#else
using MpvPlayerBase = QQuickPaintedItem;
#endif

class MpvPlayer : public MpvPlayerBase {
    Q_OBJECT
    QML_ELEMENT

    /// False in a build without libmpv: nothing will ever play.
    Q_PROPERTY(bool available READ isAvailable CONSTANT)
    Q_PROPERTY(QUrl source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(bool playing READ isPlaying NOTIFY playingChanged)
    Q_PROPERTY(bool muted READ isMuted WRITE setMuted NOTIFY mutedChanged)
    Q_PROPERTY(bool loop READ loop WRITE setLoop NOTIFY loopChanged)
    Q_PROPERTY(double position READ position NOTIFY positionChanged)
    Q_PROPERTY(double duration READ duration NOTIFY durationChanged)
    Q_PROPERTY(int videoWidth READ videoWidth NOTIFY videoGeometryChanged)
    Q_PROPERTY(int videoHeight READ videoHeight NOTIFY videoGeometryChanged)
    Q_PROPERTY(bool ready READ isReady NOTIFY readyChanged)
    /// G20, G22 — 0–100.
    Q_PROPERTY(int volume READ volume WRITE setVolume NOTIFY volumeChanged)
    /// G20 — playback speed, 0.25–3.
    Q_PROPERTY(double speed READ speed WRITE setSpeed NOTIFY speedChanged)
    /// G22 — sound only: no video is decoded and the player needs no surface
    /// (an invisible item never gets one), so it loads at once.
    Q_PROPERTY(bool audioOnly READ audioOnly WRITE setAudioOnly NOTIFY audioOnlyChanged)
    /// G20 — [{id, type ("audio"|"sub"), title, lang, selected}]
    Q_PROPERTY(QVariantList tracks READ tracks NOTIFY tracksChanged)
    /// Lets a file on this computer play. Off: only http and https addresses
    /// do, whoever supplied them (11 §3).
    Q_PROPERTY(bool localFiles READ localFiles WRITE setLocalFiles NOTIFY localFilesChanged)

public:
    explicit MpvPlayer(QQuickItem* parent = nullptr);
    ~MpvPlayer() override;

#ifdef ALOHA_WITH_MPV
    [[nodiscard]] Renderer* createRenderer() const override;
#else
    void paint(QPainter* painter) override;
#endif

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
    [[nodiscard]] int volume() const { return volume_; }
    void setVolume(int);
    [[nodiscard]] double speed() const { return speed_; }
    void setSpeed(double);
    [[nodiscard]] bool audioOnly() const { return audioOnly_; }
    void setAudioOnly(bool);
    [[nodiscard]] QVariantList tracks() const { return tracks_; }
    /// Chooses an audio or subtitle track by id; 0 turns subtitles off.
    Q_INVOKABLE void selectTrack(const QString& type, int id);

    Q_INVOKABLE void play();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void togglePlay();
    Q_INVOKABLE void seek(double seconds);
    Q_INVOKABLE void stop();

    [[nodiscard]] bool localFiles() const { return localFiles_; }
    void setLocalFiles(bool);
    /// 11 §3 — what the player opens: http and https addresses with a host,
    /// and files only where `localFiles` asks for them.
    [[nodiscard]] static bool mayPlay(const QUrl& url, bool localFiles);

    /// True when this build has libmpv at all. The video modes degrade to a
    /// poster and an explanation when it does not — 01 §7's null-service rule.
    [[nodiscard]] static bool isAvailable();
    /// libmpv and the FFmpeg it uses, as they describe themselves. Empty
    /// without libmpv. Starts a player to ask, so not for every frame.
    [[nodiscard]] static QList<MediaLibrary> libraries();

Q_SIGNALS:
    void sourceChanged();
    void playingChanged();
    void mutedChanged();
    void loopChanged();
    void positionChanged();
    void durationChanged();
    void videoGeometryChanged();
    void readyChanged();
    void volumeChanged();
    void speedChanged();
    void audioOnlyChanged();
    void tracksChanged();
    void localFilesChanged();
    /// Playback reached the end (G21's auto-advance, G22's queue).
    void finished();
    void endOfFile();
    void errorOccurred(const QString& message);

private:
    void refuse(const QString& message);

#ifdef ALOHA_WITH_MPV
    friend class MpvRenderer;
    struct Bridge;

    void handleMpvEvents();
    /// Called from the render thread once mpv_render_context_create has
    /// succeeded. Until then vo=libmpv has nowhere to draw, and a loadfile
    /// issued earlier makes mpv decide the file has no usable video output
    /// and play it as audio only.
    void onRenderContextReady();
    void loadPending();
    void setPaused(bool);
    /// playing: asked to, with something to play that is not over.
    void updatePlaying();
    void observe(const char* property, int format);
    void readTracks();

    /// Shared with the renderer, which lives on another thread and may
    /// outlast this item: libmpv wants its render context freed before the
    /// handle, and whoever lets go last does the latter.
    std::shared_ptr<mpv_handle> handle_;
    mpv_handle* mpv_ = nullptr;   // handle_.get()
    /// How the renderer reaches this item; cut when the item goes.
    std::shared_ptr<Bridge> bridge_;
    bool renderReady_ = false;
    QUrl pendingSource_;
    /// Where to start once the file has loaded; -1 for nowhere.
    double pendingSeek_ = -1;
    bool paused_ = true;
    /// The end was reached, and nothing was sought since.
    bool ended_ = false;
    /// stop() let go of the file, or it failed.
    bool stopped_ = false;
#endif

    QUrl    source_;
    bool   localFiles_ = false;
    bool   playing_ = false;
    bool   muted_   = true;   // 06 §4 — audio never starts unmuted
    bool   loop_    = false;
    bool   ready_   = false;
    double position_ = 0.0;
    double duration_ = 0.0;
    int videoWidth_  = 0;
    int videoHeight_ = 0;
    int volume_ = 100;
    double speed_ = 1.0;
    bool audioOnly_ = false;
    QVariantList tracks_;
};

}  // namespace aloha::media

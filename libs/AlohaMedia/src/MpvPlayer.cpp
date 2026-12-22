// SPDX-License-Identifier: GPL-3.0-or-later
#include "aloha/media/MpvPlayer.h"

#include <algorithm>

#include <QFile>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QQuickWindow>
#include <QtGui/qopenglfunctions.h>

#include <mpv/client.h>
#include <mpv/render_gl.h>

#include <clocale>
#include <mutex>

#include <QLoggingCategory>
#ifdef Q_OS_UNIX
#include <dlfcn.h>
#endif
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

Q_LOGGING_CATEGORY(lcMpv, "aloha.media.mpv")

namespace aloha::media {
namespace {

void* getProcAddress(void*, const char* name)
{
    QOpenGLContext* ctx = QOpenGLContext::currentContext();
    if (ctx == nullptr) {
        return nullptr;
    }
    return reinterpret_cast<void*>(ctx->getProcAddress(name));
}

void setOption(mpv_handle* mpv, const char* name, const char* value)
{
    mpv_set_option_string(mpv, name, value);
}

/// What FFmpeg may open on behalf of a stream: the network protocols an HLS
/// ladder uses, and files only where the player was told to play one.
void setProtocols(mpv_handle* mpv, bool localFiles)
{
    const QByteArray protocols = QByteArrayLiteral("http,https,httpproxy,tcp,tls,crypto,data")
                               + (localFiles ? QByteArrayLiteral(",file") : QByteArray());
    // %n% quotes the next n bytes: the list has commas of its own.
    const QByteArray option = "protocol_whitelist=%" + QByteArray::number(protocols.size())
                            + '%' + protocols;
    for (const char* name : {"demuxer-lavf-o", "stream-lavf-o"}) {
        const int rc = mpv_set_option_string(mpv, name, option.constData());
        if (rc < 0) {
            qCWarning(lcMpv) << "could not set" << name << mpv_error_string(rc);
        }
    }
}

}  // namespace

// ---------------------------------------------------------------------------
// The renderer lives on the scene-graph render thread; the item lives on the
// GUI thread, and either can go first. They share the mpv handle, which
// libmpv documents as safe to use from both, and the bridge.
// ---------------------------------------------------------------------------

struct MpvPlayer::Bridge {
    std::mutex mutex;
    MpvPlayer* item = nullptr;

    /// Runs `call` on the item's own thread, if there still is an item.
    template <typename Call>
    void post(Call call)
    {
        const std::lock_guard lock(mutex);
        if (item != nullptr) {
            QMetaObject::invokeMethod(item, [target = item, call] { call(target); },
                                      Qt::QueuedConnection);
        }
    }
};

class MpvRenderer final : public QQuickFramebufferObject::Renderer {
public:
    MpvRenderer(std::shared_ptr<mpv_handle> handle, std::shared_ptr<MpvPlayer::Bridge> bridge)
        : handle_(std::move(handle)), bridge_(std::move(bridge)) {}

    ~MpvRenderer() override
    {
        // Before handle_ is let go, which may end the player: libmpv aborts
        // when a handle is destroyed under a render context.
        if (renderContext_ != nullptr) {
            mpv_render_context_set_update_callback(renderContext_, nullptr, nullptr);
            mpv_render_context_free(renderContext_);
        }
    }

    QOpenGLFramebufferObject* createFramebufferObject(const QSize& size) override
    {
        if (renderContext_ == nullptr) {
            initialise();
        }
        QOpenGLFramebufferObjectFormat format;
        format.setAttachment(QOpenGLFramebufferObject::CombinedDepthStencil);
        return new QOpenGLFramebufferObject(size, format);
    }

    void render() override
    {
        if (renderContext_ == nullptr) {
            return;
        }
        QOpenGLFramebufferObject* fbo = framebufferObject();
        if (fbo == nullptr) {
            return;
        }
        mpv_opengl_fbo mpvFbo{static_cast<int>(fbo->handle()),
                              fbo->width(), fbo->height(), 0};
        // 0, verified against a reference frame rather than guessed: with
        // QQuickFramebufferObject, Qt already presents the FBO with the
        // orientation mpv writes, and asking mpv to flip as well renders the
        // video upside-down. The first attempt here used 1 and looked
        // plausible on a test pattern, which is why the gate compares pixels
        // against an ffmpeg-decoded reference instead of eyeballing them.
        int flipY = qEnvironmentVariableIsSet("ALOHA_MPV_FLIPY")
                        ? qEnvironmentVariableIntValue("ALOHA_MPV_FLIPY")
                        : 0;
        mpv_render_param params[]{
            {MPV_RENDER_PARAM_OPENGL_FBO, &mpvFbo},
            {MPV_RENDER_PARAM_FLIP_Y, &flipY},
            {MPV_RENDER_PARAM_INVALID, nullptr},
        };
        mpv_render_context_render(renderContext_, params);
        ++frames_;
        if (frames_ == 1) {
            qCInfo(lcMpv) << "first frame rendered into" << fbo->width() << "x"
                          << fbo->height();
        }
        // Qt 5 needed QQuickWindow::resetOpenGLState() here. Qt 6 renders
        // through the RHI, which re-establishes its own state per pass, and
        // the call was removed.
    }

private:
    void initialise()
    {
        QOpenGLContext* gl = QOpenGLContext::currentContext();
        qCInfo(lcMpv) << "render init: GL context" << (gl != nullptr)
                      << "mpv handle" << (handle_ != nullptr);
        if (gl == nullptr || handle_ == nullptr) {
            qCWarning(lcMpv) << "no current GL context; is the RHI backend OpenGL?";
            return;
        }

        mpv_opengl_init_params glInit{getProcAddress, nullptr};
        // ADVANCED_CONTROL is deliberately NOT set: it makes libmpv expect the
        // client to drive mpv_render_context_update() and honour its frame
        // flags, and a client that sets it without doing so simply never gets
        // a frame — which is exactly the black window this gate first showed.
        mpv_render_param params[]{
            {MPV_RENDER_PARAM_API_TYPE,
             const_cast<char*>(MPV_RENDER_API_TYPE_OPENGL)},
            {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &glInit},
            {MPV_RENDER_PARAM_INVALID, nullptr},
        };
        const int rc = mpv_render_context_create(&renderContext_, handle_.get(),
                                                 params);
        if (rc < 0) {
            qCWarning(lcMpv) << "mpv_render_context_create failed:"
                             << mpv_error_string(rc);
            renderContext_ = nullptr;
            return;
        }
        qCInfo(lcMpv) << "render context created";
        bridge_->post([](MpvPlayer* item) { item->onRenderContextReady(); });
        // A frame is ready: ask the item to redraw, from whatever thread
        // libmpv calls on.
        mpv_render_context_set_update_callback(
            renderContext_,
            [](void* ctx) {
                static_cast<MpvPlayer::Bridge*>(ctx)->post(
                    [](MpvPlayer* item) { item->update(); });
            },
            bridge_.get());
    }

    std::shared_ptr<mpv_handle> handle_;
    std::shared_ptr<MpvPlayer::Bridge> bridge_;
    mpv_render_context* renderContext_ = nullptr;
    int frames_ = 0;
};

// ---------------------------------------------------------------------------

QList<MediaLibrary> MpvPlayer::libraries()
{
    if (!isAvailable()) {
        return {};
    }
    std::setlocale(LC_NUMERIC, "C");
    mpv_handle* mpv = mpv_create();
    if (mpv == nullptr) {
        return {};
    }
    for (const char* name : {"config", "load-scripts", "terminal"}) {
        setOption(mpv, name, "no");
    }
    setOption(mpv, "vo", "null");
    setOption(mpv, "ao", "null");
    QString version;
    QString configuration;
    QString ffmpeg;
    if (mpv_initialize(mpv) >= 0) {
        const auto read = [mpv](const char* name) {
            char* text = mpv_get_property_string(mpv, name);
            const QString value = QString::fromUtf8(text);
            mpv_free(text);
            return value;
        };
        version = read("mpv-version");
        configuration = read("mpv-configuration");
        ffmpeg = read("ffmpeg-version");
    }
    mpv_terminate_destroy(mpv);

    if (version.startsWith(QLatin1String("mpv "))) {
        version.remove(0, 4);
    }
    // mpv is GPL unless it was configured without its GPL parts, and says
    // how it was configured since 0.36.
    QList<MediaLibrary> out;
    out.append({QStringLiteral("libmpv"), version,
                configuration.contains(QLatin1String("gpl=false"))
                    ? QStringLiteral("LGPL-2.1-or-later") : QStringLiteral("GPL-2.0-or-later")});
    // FFmpeg states its own, where its library can be asked: "LGPL version
    // 2.1 or later", "GPL version 3 or later" and the like. Where it cannot
    // (inside libmpv on Windows), it is what libmpv is.
    QString licence = out.constFirst().licence;
#ifdef Q_OS_UNIX
    using Licence = const char* (*)();
    if (const auto ask = reinterpret_cast<Licence>(dlsym(RTLD_DEFAULT, "avutil_license"))) {
        const QString text = QString::fromLatin1(ask());
        const bool lesser = text.startsWith(QLatin1String("LGPL"));
        const bool three = text.contains(QLatin1String("version 3"));
        licence = lesser ? (three ? QStringLiteral("LGPL-3.0-or-later") : QStringLiteral("LGPL-2.1-or-later"))
                         : (three ? QStringLiteral("GPL-3.0-or-later") : QStringLiteral("GPL-2.0-or-later"));
    }
#endif
    out.append({QStringLiteral("FFmpeg"), ffmpeg, licence});
    return out;
}

bool MpvPlayer::isAvailable()
{
    // ALOHA_WITH_MPV=OFF builds MpvPlayerStub.cpp instead.
#ifdef Q_OS_WIN
    // Linked with /DELAYLOAD: the library needs vulkan-1.dll, which comes with
    // the graphics driver, and a computer without one still gets the app.
    static const bool loaded = LoadLibraryW(L"libmpv-2.dll") != nullptr;
    return loaded;
#else
    return true;
#endif
}

MpvPlayer::MpvPlayer(QQuickItem* parent)
    : QQuickFramebufferObject(parent), bridge_(std::make_shared<Bridge>())
{
    bridge_->item = this;
    if (!isAvailable()) {
        return;   // setSource() says so, once there is something to play
    }

    // libmpv requires the C numeric locale; Qt may have set another, and a
    // comma decimal separator makes mpv misparse every option it is given.
    std::setlocale(LC_NUMERIC, "C");

    mpv_ = mpv_create();
    if (mpv_ == nullptr) {
        Q_EMIT errorOccurred(tr("Could not start the video engine."));
        return;
    }

    // 06 §3 — set once per handle and not user-tunable. The last three are
    // security settings rather than preferences: an embedded mpv that read
    // the host's mpv.conf and scripts directory would let a local file change
    // what this app does with a remote URL.
    setOption(mpv_, "vo", "libmpv");
    // Overridable so the Phase 0 gate can isolate hardware-decode interop
    // failures, which look exactly like a working renderer drawing black.
    setOption(mpv_, "hwdec",
              qEnvironmentVariableIsSet("ALOHA_MPV_HWDEC")
                  ? qgetenv("ALOHA_MPV_HWDEC").constData()
                  : "auto-safe");
    if (qEnvironmentVariableIsSet("ALOHA_MPV_AO")) {
        setOption(mpv_, "ao", qgetenv("ALOHA_MPV_AO").constData());   // tests: "null"
    }
    // The last frame stays at the end, and the end is not a pause: it is
    // "eof-reached", and playing on from there starts again.
    setOption(mpv_, "keep-open", "yes");
    setOption(mpv_, "keep-open-pause", "no");
    // Nothing plays before play(): not a video whose autoplay is off.
    setOption(mpv_, "pause", "yes");
    setOption(mpv_, "osc", "no");
    setOption(mpv_, "osd-level", "0");
    setOption(mpv_, "ytdl", "no");
    setOption(mpv_, "load-scripts", "no");
    setOption(mpv_, "input-default-bindings", "no");
    setOption(mpv_, "config", "no");
    setOption(mpv_, "terminal", "no");
    setOption(mpv_, "audio-display", "no");
    setOption(mpv_, "mute", "yes");
    // libmpv up to 0.41 leaves part of the table of a scaler's weights as it
    // finds it in memory when the number of weights is not a multiple of
    // four. Now and then that is a NaN, and the picture stays black. Its
    // defaults (lanczos: six; hermite: any) are such scalers; these are not.
    setOption(mpv_, "scale", "catmull_rom");
    setOption(mpv_, "cscale", "catmull_rom");
    setOption(mpv_, "dscale", "bilinear");
    // 11 §3 — certificates are checked here as everywhere else in the app.
    // libmpv's own default only since 0.41.
    setOption(mpv_, "tls-verify", "yes");
#ifdef Q_OS_LINUX
    // The AppImage brings Ubuntu's FFmpeg, which looks for the certificates
    // where Ubuntu keeps them.
    if (qEnvironmentVariableIsSet("APPIMAGE")) {
        for (const char* file : {"/etc/ssl/certs/ca-certificates.crt",
                                 "/etc/pki/tls/certs/ca-bundle.crt", "/etc/ssl/ca-bundle.pem",
                                 "/etc/ssl/cert.pem"}) {
            if (QFile::exists(QString::fromLatin1(file))) {
                setOption(mpv_, "tls-ca-file", file);
                break;
            }
        }
    }
#endif
    // A playlist from a server may name anything. FFmpeg is held to the
    // network here, so none of them reaches a file on this computer.
    setProtocols(mpv_, localFiles_);

    if (mpv_initialize(mpv_) < 0) {
        mpv_destroy(mpv_);
        mpv_ = nullptr;
        Q_EMIT errorOccurred(tr("Could not start the video engine."));
        return;
    }
    handle_ = std::shared_ptr<mpv_handle>(mpv_, [](mpv_handle* h) { mpv_terminate_destroy(h); });

    observe("time-pos", MPV_FORMAT_DOUBLE);
    observe("duration", MPV_FORMAT_DOUBLE);
    observe("pause", MPV_FORMAT_FLAG);
    observe("eof-reached", MPV_FORMAT_FLAG);
    observe("width", MPV_FORMAT_INT64);
    observe("height", MPV_FORMAT_INT64);

    // Events arrive on libmpv's own thread; the wakeup hops to ours.
    mpv_set_wakeup_callback(
        mpv_,
        [](void* ctx) {
            auto* self = static_cast<MpvPlayer*>(ctx);
            QMetaObject::invokeMethod(self, [self] { self->handleMpvEvents(); },
                                      Qt::QueuedConnection);
        },
        this);
}

MpvPlayer::~MpvPlayer()
{
    {
        const std::lock_guard lock(bridge_->mutex);
        bridge_->item = nullptr;
    }
    if (mpv_ != nullptr) {
        mpv_set_wakeup_callback(mpv_, nullptr, nullptr);
        // The renderer may hold the handle a moment longer; the sound must
        // not go on until then.
        stop();
    }
}

QQuickFramebufferObject::Renderer* MpvPlayer::createRenderer() const
{
    return new MpvRenderer(handle_, bridge_);
}

void MpvPlayer::observe(const char* property, int format)
{
    mpv_observe_property(mpv_, 0, property, static_cast<mpv_format>(format));
}

void MpvPlayer::setLocalFiles(bool on)
{
    if (localFiles_ == on) {
        return;
    }
    localFiles_ = on;
    if (mpv_ != nullptr) {
        setProtocols(mpv_, on);
    }
    Q_EMIT localFilesChanged();
}

void MpvPlayer::setSource(const QUrl& url)
{
    if (source_ == url) {
        return;
    }
    source_ = url;
    Q_EMIT sourceChanged();

    if (mpv_ == nullptr) {
        if (!url.isEmpty() && !isAvailable()) {
            refuse(tr("Video is not available on this computer."));
        }
        return;
    }
    if (url.isEmpty()) {
        // Nothing to show any more: what was playing must not go on unseen.
        pendingSource_.clear();
        stop();
        return;
    }
    ready_ = false;
    Q_EMIT readyChanged();

    if (!mayPlay(url, localFiles_)) {
        pendingSource_.clear();
        stop();
        refuse(tr("This address cannot be played."));
        return;
    }
    pendingSource_ = url;
    pendingSeek_ = -1;
    ended_ = false;
    stopped_ = false;
    updatePlaying();
    if (renderReady_ || audioOnly_) {
        loadPending();
    }
    // Otherwise the load waits for onRenderContextReady(). The item is
    // already in the scene, so the renderer is created on the next sync.
    update();
}

void MpvPlayer::onRenderContextReady()
{
    renderReady_ = true;
    loadPending();
}

void MpvPlayer::loadPending()
{
    if (mpv_ == nullptr || pendingSource_.isEmpty()) {
        return;
    }
    const QByteArray encoded = pendingSource_.toString(QUrl::FullyEncoded).toUtf8();
    pendingSource_.clear();
    const char* args[] = {"loadfile", encoded.constData(), nullptr};
    mpv_command_async(mpv_, 0, args);
}

void MpvPlayer::setMuted(bool muted)
{
    if (muted_ == muted) {
        return;
    }
    muted_ = muted;
    if (mpv_ != nullptr) {
        const int flag = muted ? 1 : 0;
        mpv_set_property(mpv_, "mute", MPV_FORMAT_FLAG, const_cast<int*>(&flag));
    }
    Q_EMIT mutedChanged();
}

void MpvPlayer::setVolume(int volume)
{
    volume = std::clamp(volume, 0, 100);
    if (volume_ == volume) {
        return;
    }
    volume_ = volume;
    if (mpv_ != nullptr) {
        double value = volume;
        mpv_set_property(mpv_, "volume", MPV_FORMAT_DOUBLE, &value);
    }
    Q_EMIT volumeChanged();
}

void MpvPlayer::setSpeed(double speed)
{
    speed = std::clamp(speed, 0.25, 3.0);
    if (qFuzzyCompare(speed_, speed)) {
        return;
    }
    speed_ = speed;
    if (mpv_ != nullptr) {
        mpv_set_property(mpv_, "speed", MPV_FORMAT_DOUBLE, &speed);
    }
    Q_EMIT speedChanged();
}

void MpvPlayer::setAudioOnly(bool on)
{
    if (audioOnly_ == on) {
        return;
    }
    audioOnly_ = on;
    if (mpv_ != nullptr) {
        setOption(mpv_, "vid", on ? "no" : "auto");
        if (on && !pendingSource_.isEmpty()) {
            loadPending();
        }
    }
    Q_EMIT audioOnlyChanged();
}

void MpvPlayer::selectTrack(const QString& type, int id)
{
    if (mpv_ == nullptr) {
        return;
    }
    const QByteArray property = type == QLatin1String("sub") ? "sid" : "aid";
    const QByteArray value = id <= 0 ? QByteArray("no") : QByteArray::number(id);
    mpv_set_property_string(mpv_, property.constData(), value.constData());
    readTracks();
}

void MpvPlayer::readTracks()
{
    QVariantList list;
    mpv_node node;
    if (mpv_ != nullptr && mpv_get_property(mpv_, "track-list", MPV_FORMAT_NODE, &node) >= 0) {
        if (node.format == MPV_FORMAT_NODE_ARRAY) {
            for (int i = 0; i < node.u.list->num; ++i) {
                const mpv_node& entry = node.u.list->values[i];
                if (entry.format != MPV_FORMAT_NODE_MAP) {
                    continue;
                }
                QVariantMap track;
                for (int k = 0; k < entry.u.list->num; ++k) {
                    const QByteArray key(entry.u.list->keys[k]);
                    const mpv_node& value = entry.u.list->values[k];
                    if (value.format == MPV_FORMAT_STRING) {
                        track.insert(QString::fromLatin1(key), QString::fromUtf8(value.u.string));
                    } else if (value.format == MPV_FORMAT_INT64) {
                        track.insert(QString::fromLatin1(key), static_cast<qlonglong>(value.u.int64));
                    } else if (value.format == MPV_FORMAT_FLAG) {
                        track.insert(QString::fromLatin1(key), value.u.flag != 0);
                    }
                }
                const QString type = track.value(QStringLiteral("type")).toString();
                if (type == QLatin1String("audio") || type == QLatin1String("sub")) {
                    list.append(QVariantMap{
                        {QStringLiteral("id"), track.value(QStringLiteral("id"))},
                        {QStringLiteral("type"), type},
                        {QStringLiteral("title"), track.value(QStringLiteral("title"))},
                        {QStringLiteral("lang"), track.value(QStringLiteral("lang"))},
                        {QStringLiteral("selected"), track.value(QStringLiteral("selected"))}});
                }
            }
        }
        mpv_free_node_contents(&node);
    }
    tracks_ = list;
    Q_EMIT tracksChanged();
}

void MpvPlayer::setLoop(bool loop)
{
    if (loop_ == loop) {
        return;
    }
    loop_ = loop;
    if (mpv_ != nullptr) {
        setOption(mpv_, "loop-file", loop ? "inf" : "no");
    }
    Q_EMIT loopChanged();
}

void MpvPlayer::setPaused(bool paused)
{
    if (mpv_ == nullptr) {
        return;
    }
    const int flag = paused ? 1 : 0;
    mpv_set_property(mpv_, "pause", MPV_FORMAT_FLAG, const_cast<int*>(&flag));
    paused_ = paused;
    updatePlaying();
}

void MpvPlayer::updatePlaying()
{
    const bool playing = !paused_ && !ended_ && !stopped_ && !source_.isEmpty();
    if (playing_ != playing) {
        playing_ = playing;
        Q_EMIT playingChanged();
    }
}

void MpvPlayer::play()
{
    if (mpv_ == nullptr) {
        return;
    }
    if (ended_) {
        // Over: from the start again.
        ended_ = false;
        seek(0);
    } else if (stopped_ && !source_.isEmpty()) {
        // Stop let go of the file.
        stopped_ = false;
        pendingSource_ = source_;
        if (renderReady_ || audioOnly_) {
            loadPending();
        }
    }
    setPaused(false);
}

void MpvPlayer::pause()
{
    setPaused(true);
}

void MpvPlayer::togglePlay()
{
    playing_ ? pause() : play();
}

void MpvPlayer::seek(double seconds)
{
    if (mpv_ == nullptr) {
        return;
    }
    if (!ready_) {
        pendingSeek_ = seconds;   // libmpv refuses while the file loads
        return;
    }
    const QByteArray target = QByteArray::number(seconds, 'f', 3);
    const char* args[] = {"seek", target.constData(), "absolute", nullptr};
    mpv_command_async(mpv_, 0, args);
}

void MpvPlayer::stop()
{
    if (mpv_ == nullptr) {
        return;
    }
    const char* args[] = {"stop", nullptr};
    mpv_command_async(mpv_, 0, args);
    pendingSource_.clear();
    pendingSeek_ = -1;
    stopped_ = true;
    ended_ = false;
    updatePlaying();
    if (ready_) {
        ready_ = false;
        Q_EMIT readyChanged();
    }
    if (position_ > 0) {
        position_ = 0;
        Q_EMIT positionChanged();
    }
}

void MpvPlayer::handleMpvEvents()
{
    if (mpv_ == nullptr) {
        return;
    }
    while (true) {
        mpv_event* event = mpv_wait_event(mpv_, 0);
        if (event == nullptr || event->event_id == MPV_EVENT_NONE) {
            break;
        }
        switch (event->event_id) {
        case MPV_EVENT_PROPERTY_CHANGE: {
            auto* prop = static_cast<mpv_event_property*>(event->data);
            if (prop->data == nullptr) {
                break;
            }
            const QLatin1StringView name(prop->name);
            if (name == QLatin1String("time-pos")) {
                if (stopped_) {
                    break;   // said before the stop, heard after it
                }
                position_ = *static_cast<double*>(prop->data);
                Q_EMIT positionChanged();
            } else if (name == QLatin1String("duration")) {
                duration_ = *static_cast<double*>(prop->data);
                Q_EMIT durationChanged();
            } else if (name == QLatin1String("pause")) {
                // Its own answer to setPaused() may be an older one: read it.
                int paused = 0;
                mpv_get_property(mpv_, "pause", MPV_FORMAT_FLAG, &paused);
                paused_ = paused != 0;
                updatePlaying();
            } else if (name == QLatin1String("eof-reached")) {
                const bool ended = *static_cast<int*>(prop->data) != 0;
                if (ended && !ended_ && !stopped_ && ready_) {
                    ended_ = true;
                    updatePlaying();
                    Q_EMIT finished();
                } else if (!ended && ended_) {
                    ended_ = false;   // sought back
                    updatePlaying();
                }
            } else if (name == QLatin1String("width")) {
                videoWidth_ = static_cast<int>(*static_cast<int64_t*>(prop->data));
                Q_EMIT videoGeometryChanged();
            } else if (name == QLatin1String("height")) {
                videoHeight_ = static_cast<int>(*static_cast<int64_t*>(prop->data));
                Q_EMIT videoGeometryChanged();
            }
            break;
        }
        case MPV_EVENT_FILE_LOADED: {
            readTracks();
            int64_t w = 0;
            int64_t h = 0;
            mpv_get_property(mpv_, "width", MPV_FORMAT_INT64, &w);
            mpv_get_property(mpv_, "height", MPV_FORMAT_INT64, &h);
            char* vo = nullptr;
            mpv_get_property(mpv_, "current-vo", MPV_FORMAT_STRING, &vo);
            char* codec = nullptr;
            mpv_get_property(mpv_, "video-codec", MPV_FORMAT_STRING, &codec);
            char* hw = nullptr;
            mpv_get_property(mpv_, "hwdec-current", MPV_FORMAT_STRING, &hw);
            qCInfo(lcMpv) << "file-loaded:" << w << "x" << h
                          << "vo=" << (vo ? vo : "(none)")
                          << "codec=" << (codec ? codec : "(none)")
                          << "hwdec=" << (hw ? hw : "(none)");
            if (w > 0) { videoWidth_ = static_cast<int>(w); }
            if (h > 0) { videoHeight_ = static_cast<int>(h); }
            if (w > 0 || h > 0) { Q_EMIT videoGeometryChanged(); }
            mpv_free(vo); mpv_free(codec); mpv_free(hw);
            // 06 §4 — this is where a deferred Shorts classification is
            // resolved: the player now knows the real dimensions and duration.
            if (stopped_) {
                break;   // stopped while it was loading
            }
            ready_ = true;
            Q_EMIT readyChanged();
            if (pendingSeek_ > 0) {
                seek(pendingSeek_);
            }
            pendingSeek_ = -1;
            break;
        }
        case MPV_EVENT_END_FILE: {
            auto* end = static_cast<mpv_event_end_file*>(event->data);
            if (end != nullptr && end->reason == MPV_END_FILE_REASON_ERROR) {
                // 06 §3 — a ladder that fails is not a dead end: the caller
                // falls back to the plain file at the current position.
                // Play tries again.
                stopped_ = pendingSource_.isEmpty();
                updatePlaying();
                Q_EMIT errorOccurred(
                    QString::fromUtf8(mpv_error_string(end->error)));
            }
            Q_EMIT endOfFile();
            break;
        }
        case MPV_EVENT_SHUTDOWN:
            return;
        default:
            break;
        }
    }
}

}  // namespace aloha::media

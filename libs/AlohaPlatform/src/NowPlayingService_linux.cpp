// SPDX-License-Identifier: GPL-3.0-or-later
// G112 — MPRIS: org.mpris.MediaPlayer2 on the session bus, which GNOME's
// and Plasma's media controls and the keyboard's media keys speak.
#include "aloha/platform/NowPlayingService.h"
#include "aloha/platform/AppIdentity.h"

#include <QCoreApplication>
#include <QDBusAbstractAdaptor>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QVariantMap>

namespace aloha::platform {
namespace {

class LinuxNowPlaying;

class MprisRoot : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2")
    Q_PROPERTY(bool CanQuit READ no)
    Q_PROPERTY(bool CanRaise READ yes)
    Q_PROPERTY(bool HasTrackList READ no)
    Q_PROPERTY(QString Identity READ identity)
    Q_PROPERTY(QString DesktopEntry READ desktopEntry)
    Q_PROPERTY(QStringList SupportedUriSchemes READ none)
    Q_PROPERTY(QStringList SupportedMimeTypes READ none)
public:
    MprisRoot(QObject* parent, NowPlayingService* service)
        : QDBusAbstractAdaptor(parent), service_(service) {}
    bool no() const { return false; }
    bool yes() const { return true; }
    QString identity() const { return QStringLiteral("Aloha Social"); }
    QString desktopEntry() const { return QStringLiteral("com.nextcloud.AlohaSocial"); }
    QStringList none() const { return {}; }
public Q_SLOTS:
    void Raise() { Q_EMIT service_->raiseRequested(); }
    void Quit() {}

private:
    NowPlayingService* service_;
};

class MprisPlayer : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2.Player")
    Q_PROPERTY(QString PlaybackStatus READ playbackStatus)
    Q_PROPERTY(QVariantMap Metadata READ metadata)
    Q_PROPERTY(qlonglong Position READ position)
    Q_PROPERTY(double Rate READ rate)
    Q_PROPERTY(double Volume READ volume)
    Q_PROPERTY(bool CanGoNext READ yes)
    Q_PROPERTY(bool CanGoPrevious READ yes)
    Q_PROPERTY(bool CanPlay READ yes)
    Q_PROPERTY(bool CanPause READ yes)
    Q_PROPERTY(bool CanSeek READ no)
    Q_PROPERTY(bool CanControl READ yes)
public:
    MprisPlayer(QObject* parent, NowPlayingService* service)
        : QDBusAbstractAdaptor(parent), service_(service) {}
    QString playbackStatus() const
    {
        return now_.title.isEmpty() ? QStringLiteral("Stopped")
             : now_.playing ? QStringLiteral("Playing") : QStringLiteral("Paused");
    }
    QVariantMap metadata() const
    {
        if (now_.title.isEmpty()) {
            return {};
        }
        QVariantMap m{
            {QStringLiteral("mpris:trackid"),
             QVariant::fromValue(QDBusObjectPath(QStringLiteral("/com/nextcloud/AlohaSocial/track")))},
            {QStringLiteral("xesam:title"), now_.title},
            {QStringLiteral("xesam:artist"), QStringList{now_.artist}},
            {QStringLiteral("mpris:length"), static_cast<qlonglong>(now_.duration * 1e6)}};
        if (now_.artwork.isValid()) {
            m.insert(QStringLiteral("mpris:artUrl"), now_.artwork.toString());
        }
        return m;
    }
    qlonglong position() const { return static_cast<qlonglong>(now_.position * 1e6); }
    double rate() const { return now_.rate; }
    double volume() const { return 1.0; }
    bool yes() const { return true; }
    bool no() const { return false; }

    void set(const NowPlaying& now)
    {
        now_ = now;
        // PropertiesChanged, so the desktop's widget follows.
        QDBusMessage signal = QDBusMessage::createSignal(
            QStringLiteral("/org/mpris/MediaPlayer2"),
            QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("PropertiesChanged"));
        signal << QStringLiteral("org.mpris.MediaPlayer2.Player")
               << QVariantMap{{QStringLiteral("PlaybackStatus"), playbackStatus()},
                              {QStringLiteral("Metadata"), metadata()},
                              {QStringLiteral("Rate"), rate()}}
               << QStringList{};
        QDBusConnection::sessionBus().send(signal);
    }

public Q_SLOTS:
    void Play() { Q_EMIT service_->playRequested(); }
    void Pause() { Q_EMIT service_->pauseRequested(); }
    void PlayPause() { Q_EMIT service_->toggleRequested(); }
    void Stop() { Q_EMIT service_->stopRequested(); }
    void Next() { Q_EMIT service_->nextRequested(); }
    void Previous() { Q_EMIT service_->previousRequested(); }

private:
    NowPlayingService* service_;
    NowPlaying now_;
};

class LinuxNowPlaying final : public NowPlayingService {
public:
    LinuxNowPlaying()
    {
        holder_ = new QObject(this);
        new MprisRoot(holder_, this);
        player_ = new MprisPlayer(holder_, this);
        QDBusConnection bus = QDBusConnection::sessionBus();
        if (bus.isConnected() && bus.registerObject(QStringLiteral("/org/mpris/MediaPlayer2"), holder_)) {
            registered_ = bus.registerService(serviceName());
            if (!registered_) {
                bus.unregisterObject(QStringLiteral("/org/mpris/MediaPlayer2"));
            }
        }
    }
    ~LinuxNowPlaying() override
    {
        if (registered_) {
            auto bus = QDBusConnection::sessionBus();
            bus.unregisterService(serviceName());
            bus.unregisterObject(QStringLiteral("/org/mpris/MediaPlayer2"));
        }
    }
    void clear() override { player_->set({}); }
    void update(const NowPlaying& now) override { player_->set(now); }
    [[nodiscard]] bool available() const override { return registered_; }

private:
    static QString serviceName() { return QStringLiteral("org.mpris.MediaPlayer2.") + QString::fromLatin1(kAppId); }
    QObject* holder_ = nullptr;
    MprisPlayer* player_ = nullptr;
    bool registered_ = false;
};

}  // namespace

std::unique_ptr<NowPlayingService> NowPlayingService::create()
{
    return std::make_unique<LinuxNowPlaying>();
}

}  // namespace aloha::platform

#include "NowPlayingService_linux.moc"

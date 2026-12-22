// SPDX-License-Identifier: GPL-3.0-or-later
// G112, 09 §2 — the System Media Transport Controls: the media keys, and the
// player in the volume flyout and on the lock screen.
#include <unknwn.h>
#include <windows.h>
#include <systemmediatransportcontrolsinterop.h>

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Media.h>
#include <winrt/Windows.Storage.Streams.h>

#include "aloha/platform/NowPlayingService.h"

#include <QCoreApplication>
#include <QPointer>

#include <algorithm>
#include <chrono>

namespace aloha::platform {
namespace {

namespace media = winrt::Windows::Media;

winrt::hstring wide(const QString& text)
{
    return winrt::hstring(text.toStdWString());
}

winrt::Windows::Foundation::TimeSpan span(double seconds)
{
    return std::chrono::duration_cast<winrt::Windows::Foundation::TimeSpan>(
        std::chrono::duration<double>(std::max(0.0, seconds)));
}

class WindowsNowPlaying final : public NowPlayingService {
public:
    WindowsNowPlaying()
        // The controls belong to a window. One that is never shown, so it
        // makes no difference which of the app's windows are open.
        : window_(CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, nullptr, nullptr,
                                  GetModuleHandleW(nullptr), nullptr))
    {
        const auto interop = winrt::get_activation_factory<media::SystemMediaTransportControls,
                                                           ISystemMediaTransportControlsInterop>();
        winrt::check_hresult(interop->GetForWindow(
            window_, winrt::guid_of<media::SystemMediaTransportControls>(),
            winrt::put_abi(controls_)));
        controls_.IsEnabled(false);
        controls_.IsPlayEnabled(true);
        controls_.IsPauseEnabled(true);
        controls_.IsStopEnabled(true);
        controls_.IsNextEnabled(true);
        controls_.IsPreviousEnabled(true);
        // Comes on a thread of the system's.
        pressed_ = controls_.ButtonPressed(
            [self = QPointer<WindowsNowPlaying>(this)](
                const auto&, const media::SystemMediaTransportControlsButtonPressedEventArgs& args) {
                const auto button = args.Button();
                if (QCoreApplication* app = QCoreApplication::instance()) {
                    QMetaObject::invokeMethod(
                        app,
                        [self, button] {
                            if (self) {
                                self->press(button);
                            }
                        },
                        Qt::QueuedConnection);
                }
            });
    }

    ~WindowsNowPlaying() override
    {
        try {
            controls_.ButtonPressed(pressed_);
            controls_.IsEnabled(false);
        } catch (const winrt::hresult_error&) {
            // Going away anyway.
        }
        DestroyWindow(window_);
    }

    void clear() override
    {
        try {
            controls_.DisplayUpdater().ClearAll();
            controls_.DisplayUpdater().Update();
            controls_.PlaybackStatus(media::MediaPlaybackStatus::Closed);
            controls_.IsEnabled(false);
        } catch (const winrt::hresult_error& error) {
            warn(error);
        }
        shown_ = {};
    }

    void update(const NowPlaying& now) override
    {
        try {
            controls_.IsEnabled(true);
            controls_.PlaybackStatus(now.playing ? media::MediaPlaybackStatus::Playing
                                                 : media::MediaPlaybackStatus::Paused);
            if (now.title != shown_.title || now.artist != shown_.artist
                || now.artwork != shown_.artwork) {
                describe(now);
            }
            media::SystemMediaTransportControlsTimelineProperties timeline;
            timeline.StartTime(span(0));
            timeline.MinSeekTime(span(0));
            timeline.EndTime(span(now.duration));
            timeline.MaxSeekTime(span(now.duration));
            timeline.Position(span(std::min(now.position, now.duration)));
            controls_.UpdateTimelineProperties(timeline);
        } catch (const winrt::hresult_error& error) {
            warn(error);
        }
        shown_ = now;
    }

    [[nodiscard]] bool available() const override { return true; }

private:
    void describe(const NowPlaying& now)
    {
        const auto updater = controls_.DisplayUpdater();
        updater.ClearAll();
        updater.Type(media::MediaPlaybackType::Music);
        updater.MusicProperties().Title(wide(now.title));
        updater.MusicProperties().Artist(wide(now.artist));
        // Windows fetches the picture itself.
        if (now.artwork.scheme() == QLatin1String("https")) {
            updater.Thumbnail(
                winrt::Windows::Storage::Streams::RandomAccessStreamReference::CreateFromUri(
                    winrt::Windows::Foundation::Uri(
                        wide(now.artwork.toString(QUrl::FullyEncoded)))));
        }
        updater.Update();
    }

    void press(media::SystemMediaTransportControlsButton button)
    {
        using Button = media::SystemMediaTransportControlsButton;
        switch (button) {
        case Button::Play: Q_EMIT playRequested(); break;
        case Button::Pause: Q_EMIT pauseRequested(); break;
        case Button::Stop: Q_EMIT stopRequested(); break;
        case Button::Next: Q_EMIT nextRequested(); break;
        case Button::Previous: Q_EMIT previousRequested(); break;
        default: break;
        }
    }

    static void warn(const winrt::hresult_error& error)
    {
        qWarning("media controls: 0x%08lx", static_cast<unsigned long>(error.code().value));
    }

    HWND window_ = nullptr;
    media::SystemMediaTransportControls controls_{nullptr};
    winrt::event_token pressed_{};
    NowPlaying shown_;
};

}  // namespace

std::unique_ptr<NowPlayingService> createWindowsNowPlaying()
{
    try {
        return std::make_unique<WindowsNowPlaying>();
    } catch (const winrt::hresult_error&) {
        return nullptr;
    }
}

}  // namespace aloha::platform

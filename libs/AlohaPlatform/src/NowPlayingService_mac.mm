// SPDX-License-Identifier: GPL-3.0-or-later
// G112 — MPNowPlayingInfoCenter and MPRemoteCommandCenter: the Now Playing
// widget in Control Centre and the keyboard's media keys.
#include "aloha/platform/NowPlayingService.h"

#import <MediaPlayer/MediaPlayer.h>

namespace aloha::platform {
namespace {

class MacNowPlaying final : public NowPlayingService {
public:
    MacNowPlaying()
    {
        MPRemoteCommandCenter* center = [MPRemoteCommandCenter sharedCommandCenter];
        const auto bind = [](MPRemoteCommand* command, std::function<void()> fn) {
            command.enabled = YES;
            [command addTargetWithHandler:^MPRemoteCommandHandlerStatus(MPRemoteCommandEvent*) {
                fn();
                return MPRemoteCommandHandlerStatusSuccess;
            }];
        };
        bind(center.playCommand, [this] { Q_EMIT playRequested(); });
        bind(center.pauseCommand, [this] { Q_EMIT pauseRequested(); });
        bind(center.togglePlayPauseCommand, [this] { Q_EMIT toggleRequested(); });
        bind(center.nextTrackCommand, [this] { Q_EMIT nextRequested(); });
        bind(center.previousTrackCommand, [this] { Q_EMIT previousRequested(); });
        bind(center.stopCommand, [this] { Q_EMIT stopRequested(); });
    }

    void clear() override
    {
        [MPNowPlayingInfoCenter defaultCenter].nowPlayingInfo = nil;
        [MPNowPlayingInfoCenter defaultCenter].playbackState = MPNowPlayingPlaybackStateStopped;
    }

    void update(const NowPlaying& now) override
    {
        NSMutableDictionary* info = [NSMutableDictionary dictionary];
        info[MPMediaItemPropertyTitle] = now.title.toNSString();
        info[MPMediaItemPropertyArtist] = now.artist.toNSString();
        info[MPMediaItemPropertyPlaybackDuration] = @(now.duration);
        info[MPNowPlayingInfoPropertyElapsedPlaybackTime] = @(now.position);
        info[MPNowPlayingInfoPropertyDefaultPlaybackRate] = @(now.rate);
        info[MPNowPlayingInfoPropertyPlaybackRate] = @(now.playing ? now.rate : 0.0);
        [MPNowPlayingInfoCenter defaultCenter].nowPlayingInfo = info;
        [MPNowPlayingInfoCenter defaultCenter].playbackState =
            now.playing ? MPNowPlayingPlaybackStatePlaying : MPNowPlayingPlaybackStatePaused;
    }

    [[nodiscard]] bool available() const override { return true; }
};

}  // namespace

std::unique_ptr<NowPlayingService> NowPlayingService::create()
{
    return std::make_unique<MacNowPlaying>();
}

}  // namespace aloha::platform

<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<div align="center">

# Aloha Social for desktop

**Aloha Social and the fediverse in one calm, fast, native desktop app for Windows and Linux.**

For macOS, use the separate [native Apple app](https://github.com/AlohaSocial/Apple).
macOS builds remain available as CI artifacts, but this repository does not
publish them as official desktop release downloads.

Sign in to Aloha Social (via Nextcloud), Mastodon or another Fediverse server
with a compatible Mastodon API. Explore text, photos, video, shorts, audio and
news from federated platforms such as Pixelfed and PeerTube through your server,
subject to the features and federation it supports.

<img src="docs/media/native-looks.gif" alt="Aloha Social on Windows 11, GNOME and KDE Plasma, in light and dark" width="900">

<sub>Windows 11 · GNOME · KDE Plasma, light and dark — <a href="docs/media/native-looks.mp4">watch as video</a></sub>

</div>

---

## Why you'll like it

- 🪟 **Native on Windows and Linux.** Fluent and Mica on Windows 11, libadwaita
  header bars on GNOME, Breeze and your colour scheme on KDE Plasma. Your accent
  colour, your fonts, your dark mode — not a web page in a frame.
- 🌈 **One app for the fediverse.** A timeline, a photo grid, a video channel,
  vertical shorts, podcasts and news — each with a view made for it.
- 🧘 **Built to be calm.** Focus mode, Catch up, a break reminder, no counts if you'd
  rather not see them, and a timeline that never jumps under your eyes.
- ⌨️ **Made for a keyboard and a mouse.** J/K to move, L to favorite, Space to peek,
  Ctrl+K to go anywhere, right-click for everything, drag and drop in and out.
- ☁️ **Best with Aloha Social on Nextcloud.** Attach from your Files, back up your account into them,
  start a Talk call, bridge to Bluesky, and — only if you switch it on — let your own
  Nextcloud Assistant help you write.
- 🔒 **Private by design.** No tracking, no analytics, no AI on your computer. Links
  from strangers can't open things they shouldn't.

## Download

Get it from the **[latest release](https://github.com/AlohaSocial/Desktop/releases/latest)**:

| | File | Needs |
|---|---|---|
| **Windows** | `…-windows-x86_64-setup.exe` or `…-windows-arm64-setup.exe` to install, or the matching `.zip` to run without installing | Windows 11 on x86-64 or ARM64 |
| **Linux** | `…-linux-x86_64.flatpak` / `….AppImage`, or `…-linux-aarch64.flatpak` / `….AppImage` | a 64-bit x86 or ARM computer. The Flatpak runs on any distribution with Flatpak; the AppImage from Ubuntu 24.04, Debian 13 or Fedora 40 |

For macOS downloads, see [Aloha Social for Apple platforms](https://github.com/AlohaSocial/Apple).

**The direct-download Windows packages are not signed yet**, so Windows SmartScreen
asks before the first start. Choose *More info*, then *Run anyway*.

On Windows ARM64, a graphics driver providing OpenGL 2.1 or later is required.
Qt's ARM64 distribution does not include its software OpenGL fallback. If your
GPU driver lacks OpenGL, try Microsoft's [OpenCL, OpenGL, and Vulkan Compatibility Pack](https://apps.microsoft.com/detail/9nqpsl29bfff).
The ARM64 package startup test in CI uses a pinned, external Mesa llvmpipe WGL
renderer (not included in the release); physical ARM64 devices and hardware
video acceleration have not yet been verified.

On Linux, select the file matching your architecture (run `uname -m` if unsure). Install the Flatpak with `flatpak install --user AlohaSocial-*.flatpak`, or make
the AppImage executable with `chmod +x AlohaSocial-*.AppImage` and start it. `SHA256SUMS`
in the release has the checksum of every file.

[![Get it from the Snap Store](https://snapcraft.io/en/dark/install.svg)](https://snapcraft.io/aloha-social)

Aloha Social is available from the Snap Store's **edge** channel for preview
on amd64 and arm64 Linux systems. Install with:

```sh
sudo snap install aloha-social --edge
```

The edge channel is a preview, not a stable release. See the
[Snap build, validation and release guide](docs/snap-store-release.md).

The app tells you when there is a newer version; you download it yourself. The Flatpak
does not look for new versions, so check the releases page now and then.

### Native Linux packages

DEB and RPM packaging and an Open Build Service release workflow are also
provided for Debian 13, Ubuntu 26.04, Fedora 44, openSUSE Tumbleweed and
openSUSE Leap 16.0 (amd64/x86_64 and arm64/aarch64). These are CI test
targets, **not an announcement that packages have been published**. Check
the successful package build and install-test artifacts for your exact
distribution and architecture before use. Ubuntu 24.04's distribution Qt
version is below the project's Qt 6.8 minimum; use the existing AppImage or
Flatpak there.

The [native Linux maintainer guide](docs/native-linux-obs.md) explains how
to build and verify the packages, configure the signed OBS repositories,
and enable release automation. Once a matching repository is actually
published and its signing key is verified and installed, the usual
`sudo apt install aloha-social`, `sudo dnf install aloha-social` or
`sudo zypper install aloha-social` commands will work; the system package
manager also handles updates. No third-party repository is added silently.


## Native on Windows, GNOME and KDE Plasma

The posts look the same everywhere. Everything around them is your desktop's own:
title bars, menus, controls, fonts, accent colour, light and dark.

| GNOME (libadwaita) | KDE Plasma (Breeze) | Windows 11 (Fluent) |
|---|---|---|
| <img src="docs/media/feed-adwaita-light.webp" alt="Aloha Social on GNOME"> | <img src="docs/media/feed-breeze-light.webp" alt="Aloha Social on KDE Plasma"> | <img src="docs/media/feed-fluent-light.webp" alt="Aloha Social on Windows 11"> |
| <img src="docs/media/feed-adwaita-dark.webp" alt="Aloha Social on GNOME, dark"> | <img src="docs/media/videos-breeze-dark.webp" alt="Videos on KDE Plasma, dark"> | <img src="docs/media/feed-fluent-dark.webp" alt="Aloha Social on Windows 11, dark"> |

## Every kind of post, with a view made for it

<img src="docs/media/photos-fluent-dark.webp" alt="The Photos grid with a post open beside it, on Windows 11 in dark mode" width="100%">

- **My Feed** — the people and hashtags you follow, plus Local, Global, *For you*
  and feeds you pin yourself: lists, hashtag groups, bookmarks.
- **Photos** — a full-bleed grid, as Pixelfed does it, with 24-hour shorts across the top.
- **Videos** — a watch page with *Continue watching*, and a pop-out player that
  floats above your work.
- **Shorts** — vertical video, one at a time, J and K to move.
- **Audio** — podcasts and music in a mini player that follows you through the app,
  with your system's media keys and Now Playing.
- **News** — the links your people are sharing.
- **Activities, Direct messages, Discover, Search, Lists** — all there.

## Reading that respects your time

<div align="center">
<img src="docs/media/scroll-and-peek.gif" alt="Scrolling the feed, peeking at a post with Space, then switching to dark mode" width="900">

<sub>Scroll, peek at a post with Space, switch to dark — <a href="docs/media/scroll-and-peek.mp4">watch as video</a></sub>
</div>

- **Quick Look** — press Space on any post to see it whole without losing your place.
- **Read as article** — a long thread as one calm page, with minutes to read and a serif option.
- **Catch up** — everything since you last looked, by person and by kind.
- **Focus** — one switch: no numbers, no boosts, no trends, notifications held until you're back.
- **Open where you left off** — the same feed, the same post, the same place in the list.
- **Translate** — a post or a whole thread, through your own server.
- **Share as image** — a post as a clean card to paste anywhere.
- **Windows and columns** — open a thread in its own window, add an Activities or
  Trends column on a wide screen, or keep a mini timeline floating on top.

<img src="docs/media/peek-fluent-dark.webp" alt="Quick Look on a post, on Windows 11 in dark mode" width="49%"> <img src="docs/media/share-image-breeze-light.webp" alt="Share as image, on KDE Plasma" width="49%">

## Writing, without the friction

<img src="docs/media/composer-adwaita-light.webp" alt="The composer on GNOME" width="55%" align="right">

- Drafts, scheduled posts, polls, threads, quotes and content warnings.
- Mention and hashtag suggestions, custom emoji, and a gentle warning before you post
  a picture without a description.
- Eight photo filters and a focal point, so crops keep what matters.
- Drop a picture or a link anywhere on the window to start a post — or turn on a
  shortcut that opens the composer from any app.
- With Nextcloud: attach from your Files, keep drafts in sync with the web and
  your other devices, add a place or a GIF,
  post a 24-hour short, and — only when you switch it on — ask your own Nextcloud Assistant to
  proofread, rephrase, describe a picture or summarise a thread.

<br clear="right">

## Make it yours

<div align="center">
<img src="docs/media/themes.gif" alt="Standard, Warm, High contrast, Dark, Dim and Black themes" width="900">

<sub>Standard · Warm · High contrast · Dark · Dim · Black — <a href="docs/media/themes.mp4">watch as video</a></sub>
</div>

Themes over your system's look, three densities, serif body text, a reading-column
width, text from 80 % to 200 %, reduced motion, optional sounds. How many favorites,
boosts and followers there are stays out of sight until you switch *Show the numbers*
on. Settings are searchable.

<img src="docs/media/settings-breeze-light.webp" alt="Appearance settings on KDE Plasma" width="100%">

**For everyone:** full keyboard access, screen-reader names on every control, colour
contrast checked by the test suite (WCAG AA in every look, AAA in high contrast),
English and German, and right-to-left layouts.

## Nextcloud superpowers

The desktop client connects to servers via the Mastodon API. Features vary by
server; with [Aloha Social on Nextcloud](https://github.com/AlohaSocial/social)
and the relevant Nextcloud apps enabled, it can do more:

- **Your Files** — attach from them, save media into them, keep drafts in sync, and
  back up your whole account into them every day or week.
- **Talk** — start a call from a conversation.
- **Bluesky** — be on Bluesky with your own handle, follow Bluesky feeds, see what's trending there.
- **Collections, statistics, your year, on this day** — and the server's own switches.
- **Moderation** — reports and accounts, for the people who keep a server kind.

## Safe and private

- Filters, mutes, blocks, server blocks, reports and notification rules — kept on your
  server, so they apply in every app.
- No analytics, no crash reporters, no telemetry, no AI running on your computer. The
  only text that goes to your server's AI provider is a post you ask it to translate —
  or, if you switch on the Nextcloud Assistant, what you ask it to help with.
  ([The full statement](docs/10-ai-features.md).)
- Links in posts open straight away only if they are web pages; links to other apps
  ask first, and the dangerous kinds never open.

## Build it

The public release targets Linux and Windows. The macOS Qt build and DMG remain
available for development and CI testing; the native Apple app is the official
macOS distribution.

You need Qt 6.8 or newer (Qt Quick, Quick Controls, SVG, Multimedia, WebSockets,
Network, Sql, Shader Tools and Linguist Tools, and DBus on Linux), CMake 3.28+,
Ninja, a C++23 compiler (Clang 17, GCC 13 or Visual Studio 2022), OpenSSL 3.0 or
newer with its headers, and libmpv for video. `-DALOHA_WITH_MPV=OFF` builds without
libmpv and without video.

| | OpenSSL and libmpv |
|---|---|
| macOS | `brew install openssl@4 mpv` |
| Debian, Ubuntu | `apt install libssl-dev libmpv-dev` |
| Fedora | `dnf install openssl-devel mpv-libs-devel` |
| Windows | `fetch-openssl.ps1` and `fetch-libmpv.ps1` in `app/packaging/windows/`; then set `OPENSSL_ROOT_DIR` and `MPV_ROOT`, and put their `bin` folders on the `PATH` |

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DALOHA_WITH_MPV=ON -DALOHA_BUILD_TESTS=ON
cmake --build build
ctest --test-dir build
```

On macOS with Homebrew, add `-DCMAKE_PREFIX_PATH=$(brew --prefix)`. The app is
`build/bin/alohasocial` (an `.app` bundle on macOS).

Handy for trying things: `alohasocial --compose "Hello"`, `alohasocial --open <link>`,
`alohasocial alohasocial://tag/photography`, `alohasocial --help`, and `ALOHA_LOOK=adwaita|breeze|fluent|mac`
or `ALOHA_LANG=de` to see another look or language.

Want to change something? [CONTRIBUTING.md](CONTRIBUTING.md) is one page.

## Status

The Qt desktop app is distributed for Windows and Linux. Development and CI
retain macOS builds and DMG artifacts; the native Apple app is the macOS product.
Every change is built and tested on Linux, Windows and macOS against a mock
server. Sign-in goes to Windows Credential Manager and the Secret Service
(GNOME Keyring, KDE Wallet, KeePassXC); the Secret Service is tested against a
stand-in service.
If something doesn't work for you, please
[open an issue](https://github.com/AlohaSocial/Desktop/issues).
[docs/14](docs/14-open-questions.md) lists what live servers and real desktops still
have to settle.

## How it's built

| | |
|---|---|
| UI | Qt 6, Qt Quick / QML, the platform's own Quick Controls style where there is one |
| Language | C++23 |
| Storage | SQLite (WAL), and a disk cache for pictures |
| Video and audio | libmpv, dynamically linked |
| Signatures | OpenSSL's libcrypto, dynamically linked, for the list of the Aloha Directory only |
| Platform layer | one library, `AlohaPlatform`, for everything per-OS: window chrome, tray, notifications, media keys, global shortcut, credentials |
| Tests | Qt Test against a mock server, and an offscreen harness for screenshots |

Nine libraries mirror the [Apple app](https://github.com/AlohaSocial/Apple)'s packages
one for one. The design documents in [`docs/`](docs/) are the contract the code
follows — start with [docs/00](docs/00-overview.md), [docs/01](docs/01-architecture.md)
and [docs/05](docs/05-core-ui.md).

## Licence

[GPL-3.0-or-later](LICENSE). Qt (LGPL), libmpv (LGPL or GPL, depending on the
package) and OpenSSL (Apache-2.0) are dynamically linked; the notices are in [`LICENSES/`](LICENSES/) and in Settings → About. See
[ACKNOWLEDGEMENTS.md](ACKNOWLEDGEMENTS.md).

There are no secrets in this repository: the app registers itself with each server
when you sign in.

## Acknowledgements

The desktop sibling of [Aloha Social for iPhone, iPad and Mac](https://github.com/AlohaSocial/Apple)
and [Aloha Social for Android](https://github.com/AlohaSocial/Android), made for
[Nextcloud Social](https://github.com/AlohaSocial/social). The Apple app in turn owes
much to [Ice Cubes](https://github.com/Dimillian/IceCubesApp) by Thomas Ricouard.

<sub>The people, posts and pictures in the screenshots are made up; the pictures were drawn for them.</sub>

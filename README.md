# Aloha Social for desktop

A fediverse client for **macOS, Windows and Linux**, built with Qt 6 and C++20.

This is the desktop sibling of [Aloha Social for Apple platforms](../Apple) —
the same product, the same server contract, the same six content modes, the same
composer — rendered through a different toolkit and shaped to a machine with a
keyboard, a pointer and a window that stays open.

Aloha Social speaks the Mastodon client API, so it works with Mastodon,
GoToSocial, Akkoma and anything else that serves that protocol. Its primary
target is [Nextcloud Social](https://github.com/nextcloud/social), and it goes
further there: photo, video, short-video, news and story experiences built on
the extensions that server publishes alongside the Mastodon surface.

Text posts. Photos, the way Pixelfed does them. Long video, the way PeerTube
does it. Short vertical video, the way Loops does it. Audio. One app, one
account list, three operating systems.

**Status: implemented, pre-release.** Nine static libraries, a Qt Quick
front end, and a test suite that runs on every build. Everything below `docs/`
is the contract the implementation satisfies, and
[docs/13](docs/13-implementation-plan.md) is the plan it was built against.

What it has **not** had is a live Nextcloud Social instance. Every
Nextcloud-specific route is exercised against `MockServer`, which was written
from the same specification — so it agrees with this client by construction.
[docs/14 §3](docs/14-open-questions.md) is the list a running instance has to
settle.

## What the desktop changes

Three things, and only three, distinguish this from the Apple app as a product.
Everything else is a difference in toolkit, not in behaviour.

1. **Live updates where the server has them.** A desktop app holds a
   WebSocket open, so where a server offers streaming the timeline is live and
   polling runs underneath as a safety net. Nextcloud Social does **not** offer
   it — see the third risk below — so against the primary target this app
   polls, and says so in Settings rather than implying otherwise.
   [docs/08](docs/08-notifications-sync.md)
2. **The chrome follows local convention; the content does not.** The timeline
   row, the six modes, the composer and the media viewer are pixel-identical on
   all three platforms. The title bar, menu bar, sidebar styling, control
   metrics and modifier key are each platform's own.
   [docs/05 §2](docs/05-core-ui.md)
3. **No on-device AI.** Apple's `FoundationModels` has no counterpart here and
   bundling a local model was declined. Server-side translation survives;
   rewrite, summarise and alt-text generation do not.
   [docs/10](docs/10-ai-features.md)

Everything Apple-platform-specific — widgets, Shortcuts, Handoff, Spotlight,
Live Activities, the share extension, the watch and TV apps, push — is dropped,
and [docs/00 §7](docs/00-overview.md) records what took each one's place.

## Technical shape

| | |
|---|---|
| Toolkit | Qt 6.10 LTS (LGPLv3, dynamically linked), Qt Quick / QML |
| Language | C++20 |
| Build | CMake 3.28+, Ninja |
| Persistence | SQLite via Qt Sql, WAL |
| Video | libmpv (LGPL build) in a `QQuickRhiItem` |
| Credentials | OS credential store via QtKeychain |
| Async | C++20 coroutines over QCoro |
| Platforms | macOS 14+, Windows 11, Linux glibc 2.35+ |

Nine static libraries mirroring the Apple app's eight Swift packages one-for-one,
plus `AlohaPlatform` — the only place in the tree where `#ifdef Q_OS_*`,
Objective-C++ and C++/WinRT are allowed. [docs/01](docs/01-architecture.md)

## Reading order

| Document | What it settles |
|---|---|
| [docs/00-overview.md](docs/00-overview.md) | Scope, platforms, what is dropped and why, success criteria |
| [docs/01-architecture.md](docs/01-architecture.md) | Libraries, dependency policy, threading, QML rules, the platform layer |
| [docs/02-server-api.md](docs/02-server-api.md) | The server contract — a port of the Apple document, plus streaming |
| [docs/03-auth-and-accounts.md](docs/03-auth-and-accounts.md) | API base discovery, OAuth with a loopback redirect, credential storage |
| [docs/04-data-model.md](docs/04-data-model.md) | SQLite schema, decoding rules, gaps, cache policy, migrations |
| [docs/05-core-ui.md](docs/05-core-ui.md) | The three chromes, timelines, threads, profiles, menus, settings |
| [docs/06-media-modes.md](docs/06-media-modes.md) | Photos, Video, Shorts, Audio, News, Stories, the media viewer |
| [docs/07-composer.md](docs/07-composer.md) | Posting: text, media, games, the short card, drafts, scheduling |
| [docs/08-notifications-sync.md](docs/08-notifications-sync.md) | Streaming, polling, desktop notifications, markers |
| [docs/09-platforms-integrations.md](docs/09-platforms-integrations.md) | Per-OS integration, the tray, media keys, the CLI, link routing |
| [docs/10-ai-features.md](docs/10-ai-features.md) | What survived, what did not, and the privacy statement |
| [docs/11-safety-privacy-distribution.md](docs/11-safety-privacy-distribution.md) | Moderation, privacy, signing, packaging, LGPL obligations |
| [docs/12-conventions-quality.md](docs/12-conventions-quality.md) | C++ and QML conventions, testing, accessibility, CI, budgets |
| [docs/13-implementation-plan.md](docs/13-implementation-plan.md) | Ten phases with acceptance criteria |
| [docs/14-open-questions.md](docs/14-open-questions.md) | Decisions taken, what to verify, and where this is likely wrong |

The numbering matches the Apple set document-for-document, so the two can be
diffed. One file is renamed: `11-safety-privacy-appstore.md` is
`11-safety-privacy-distribution.md` here, because there is no App Store.

Documents 02, 03 and 04 are **ports, not rewrites** — the server contract does
not change with the client language, and where they differ from the Apple
originals the difference is called out inline.

## The three riskiest things in here

Stated on the front page because a specification that hides its risks is not
worth reading.

1. **libmpv inside a Qt Quick scene graph.** The whole architecture assumes QML
   composites over hardware-decoded video at full rate on three platforms
   including Wayland. It forces the OpenGL rendering backend application-wide.
   [Phase 0](docs/13-implementation-plan.md) exists to retire this before
   anything is built on it. [docs/01 §8](docs/01-architecture.md)
2. **Accessibility.** The Apple app gets VoiceOver, Dynamic Type and Full
   Keyboard Access largely from the framework. Here every one is work, and the
   estimate is a guess. [docs/12 §3](docs/12-conventions-quality.md)
3. **Streaming against Nextcloud Social.** It has no streaming API and no Web
   Push, deliberately: `InstanceService` returns an empty `urls` object so
   clients fall back to polling immediately rather than after a timeout. The
   `StreamingClient` here is written and tested, and against that server it
   never connects. Until
   [docs/14 §4](docs/14-open-questions.md)'s upstream proposal lands, the
   primary target polls — which is what the Apple app already does, so this is
   a disappointment rather than a defect. It is not advertised as a feature.

## Licence

GPL-3.0-or-later (`LICENSE`). Qt and libmpv are LGPL and are dynamically linked; the
obligations that follow are specified in
[docs/11 §7](docs/11-safety-privacy-distribution.md) and are not optional.

**libmpv must be built in its LGPL configuration** against an LGPL FFmpeg. A GPL
libmpv would relicense the whole application, and CI asserts it has not.

There are no secrets in this repository and there will be none: OAuth clients
are registered at runtime per instance, so there is no app-wide client id or
secret to leak.

## Acknowledgements

The specification and the product are
[Aloha Social for Apple platforms](../Apple)', which in turn owes its
architectural debt to [Ice Cubes](https://github.com/Dimillian/IceCubesApp) by
Thomas Ricouard.

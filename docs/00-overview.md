# 00 — Overview

## 1. What this is

Aloha Social for desktop: a native client for the fediverse, built with Qt 6 and
C++23, distributed for **Windows and Linux**. macOS remains a development and
testing platform; the separate [native Apple app](https://github.com/AlohaSocial/Apple)
is the supported macOS client.

It is the same product as [the Apple app](../../Apple/docs/00-overview.md) — the
same server contract, the same data model, the same six content modes, the same
composer, the same moderation tools — rendered through a different toolkit and
shaped to the desktop. Where this specification is silent, the Apple document of
the same number is the answer.

The product thesis is unchanged: **the fediverse's four content shapes — text,
photo, long video, short video — deserve four idiomatic experiences inside one
app, not one timeline that renders all four badly.**

What the desktop adds, which the phone could not have: a window that stays open.
That single fact changes the sync model ([08](08-notifications-sync.md)), makes
a live WebSocket the normal case rather than an upgrade, and makes a tray
presence worth more than a widget.

## 2. Positioning decision

**Nextcloud-first, Mastodon-compatible.** Identical to
[Apple 00 §2](../../Apple/docs/00-overview.md). Capability detection at runtime,
never a hardcoded server list; every Nextcloud extension behind a flag; fully
usable with every flag off.

One addition the desktop makes possible: on first launch the app looks for a
**Nextcloud Desktop client** installation and offers its configured servers as
one-tap sign-in targets. See [03 §9](03-auth-and-accounts.md).

## 3. Platforms

| Platform | Minimum | Role |
|---|---|---|
| macOS | 15.0 (Sequoia), on Apple Silicon | Development, testing and CI DMG artifact; no official Qt release download. |
| Windows | 11 (22H2) | Full feature set. |
| Linux | the Flatpak anywhere; the AppImage from glibc 2.39 (Ubuntu 24.04, Debian 13, Fedora 40) | Full feature set. X11 and Wayland. |

Toolchain: **Qt 6** (6.8 or newer, LGPLv3, dynamically linked), **C++23**,
**CMake 3.28+**, Ninja. Compilers: Apple Clang 15+, MSVC 19.38+, GCC 13+ /
Clang 17+.

The no-legacy stance of the Apple app is kept deliberately. Three OS versions
and one Qt LTS mean one code path per feature; Qt 6.10's `QQuickRhiItem`,
`ListView` reuse and scene-graph improvements are all load-bearing here and none
of them exist in 6.5.

**Not in scope:** Android, iOS, embedded. The C++ core carries no desktop
assumption and the QML is layered so a compact shell could be added, but nothing
below `libs/AlohaUI/` is specified, built or tested for them. See
[14 §2](14-open-questions.md).

## 4. The four content shapes

Unchanged from [Apple 00 §4](../../Apple/docs/00-overview.md) and specified in
full in [06](06-media-modes.md).

| Mode | Inspired by | Server support |
|---|---|---|
| **Home** (text) | Mastodon | Universal |
| **Photos** | Pixelfed | `only_media=true` on Nextcloud Social; client-side filter elsewhere |
| **Video** | PeerTube | `only_video=true` on Nextcloud Social; client-side filter elsewhere |
| **Shorts** | Loops | Client-side classification everywhere |
| **News** | — | `only_news=true` on Nextcloud Social only; hidden elsewhere |
| **Audio** | — | Client-side classification everywhere |

## 5. Relationship to the Apple app

**No shared code.** Swift 6 and C++20 share no runtime, and a bridging layer
would constrain both. What is shared is the specification, and that sharing is
load-bearing:

- **Documents 02, 03 and 04** — the server contract, authentication, and the
  data model — are ports, not rewrites. Where they differ from the Apple
  originals it is because the platform forced it (loopback OAuth redirects,
  SQLite instead of SwiftData), and each difference is called out inline.
- **Documents 05, 06 and 07** — core UI, modes, composer — keep every product
  rule and every server workaround. What changes is the rendering technology and
  the desktop chrome.
- **The fixture corpus and the mock-server configurations** from
  [Apple 12 §2](../../Apple/docs/12-conventions-quality.md) are copied verbatim
  into this repository. Two clients decoding the same captured JSON is the only
  way to know they agree.

When a server behaviour is discovered here, the Apple document is amended too.
The two specifications are meant to be diffed.

## 6. In scope for 1.0

Everything in [Apple 00 §5](../../Apple/docs/00-overview.md), except as noted in
§7 below. Concretely:

- Unlimited accounts across mixed servers, fast switching, per-account settings.
- All Mastodon timelines; full thread view; edit history; quotes and emoji
  reactions where the server has them.
- Profiles with the complete relationship control set, including the bell and
  hide-boosts.
- Notifications: v2 grouped where available, policy screen, requests inbox,
  markers.
- Search, Explore, trends, suggestions, directory, the follow constellation.
- Composer: text with autocomplete, CWs, visibility, language, replies, threads,
  polls, media with alt text, the three games, the short-post card, the eight
  image adjustments, drafts, scheduled posts.
- Six media modes, 24-hour shorts, the shared media viewer.
- Filters v2, domain blocks, blocked/muted management, the moderator surface.
- **Live updates over WebSocket** where the server has streaming, with polling
  underneath — see [08](08-notifications-sync.md).
- Desktop integration: tray/menu-bar presence, native notifications, system
  media controls, drag-and-drop and file-handler registration, a global compose
  hotkey, URL-scheme and fediverse-link routing.
- Native release packaging for Windows and Linux, with update notifications.
- Full keyboard access, screen-reader labelling, adjustable text scale, light and
  dark, seven themes.
- Qt Linguist catalogs, English complete, RTL verified.

## 7. Explicit non-goals for 1.0

Everything in [Apple 00 §6](../../Apple/docs/00-overview.md) — no account
creation, no instance administration beyond moderation, no Files browser beyond
the composer's picker, no PeerTube upload, no custom feed algorithm, no
cross-account merged timeline, no cloud sync — plus the following, which exist on
Apple platforms and have no worthwhile desktop equivalent:

| Dropped | Why | What replaces it |
|---|---|---|
| **watchOS and tvOS apps** | No Qt target, no device. | Nothing. |
| **On-device rewrite, alt-text generation, summarise** | `FoundationModels` is Apple-only and bundling a local model is a 1–4 GB dependency with a per-OS backend matrix. | Nothing. Server translation stays. See [10](10-ai-features.md). |
| **Widgets** | `WidgetKit` is Apple-only; Windows 11 widgets need an MSIX-hosted web app; Linux has no common surface. | The tray popover — [09 §4](09-platforms-integrations.md). |
| **App Intents / Shortcuts** | Apple-only. | A command-line interface and a D-Bus interface — [09 §8](09-platforms-integrations.md). |
| **Handoff** | Apple-only, and requires an Apple-platform peer. | Nothing. Local session restore is unaffected. |
| **Spotlight indexing** | Per-OS, and two of the three have no good API. | Nothing. In-app search is unaffected. |
| **Live Activities** | Apple-only. | Taskbar/dock progress and the tray popover — [09 §4](09-platforms-integrations.md). |
| **Web Push / the Nextcloud push proxy** | Both terminate at APNs. | WebSocket streaming, which a desktop app can hold open. |
| **Share extension** | No cross-platform analogue. | File-handler registration, drag-and-drop, clipboard, global hotkey — [09 §7](09-platforms-integrations.md). |
| **Picture-in-Picture (system)** | `AVPictureInPictureController` requires `AVPlayer`; the player here is libmpv. | A detachable always-on-top player window — [06 §3](06-media-modes.md). |

Nothing in this table is a feature of the *product*. They are features of Apple's
operating systems, and the Apple app should keep every one of them.

## 8. Vocabulary

As [Apple 00 §7](../../Apple/docs/00-overview.md) — instance, account, API base,
capability, status/post, boost, mode, short — plus:

| Term | Meaning |
|---|---|
| **Library** | One of the nine static libraries under `libs/`. The Apple app calls these *packages*. |
| **Chrome** | The per-OS window furniture: title bar, menu bar, sidebar styling, toolbar, controls. Varies by platform; see [05 §2](05-core-ui.md). |
| **Content layer** | Everything inside the chrome: timeline rows, modes, composer, media viewer. Identical on all three platforms. |
| **Platform layer** | `libs/AlohaPlatform`, the only place `#ifdef Q_OS_*`, Objective-C++ and C++/WinRT are allowed. |

## 9. Success criteria for 1.0

1. A person adds a Nextcloud Social account and reads their home timeline in
   under 30 seconds from app launch, including on an instance that has **not**
   applied the root-rewrite rules, on all three operating systems.
2. The same build, unmodified, signs into `mastodon.social` and works.
3. Cold launch to first painted timeline row, from cache, under 400 ms on a 2021
   laptop-class machine.
4. Every screen operable from the keyboard alone, and labelled for VoiceOver,
   Narrator and Orca.
5. Shorts mode scrolls at the display's refresh rate with a 3-item preload and no
   dropped frames, on all three platforms.
6. Beyond Qt, no runtime dependency that is not listed and justified in
   [01 §1](01-architecture.md).
7. `git clone && cmake --preset <os> && cmake --build` produces a running app on
   a clean machine with only a Qt installation present.

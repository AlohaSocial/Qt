# 01 — Architecture

## 1. Dependency policy

The Apple app's rule is *zero third-party runtime dependencies*. That rule was
possible because Apple ships a framework for everything. Qt does not ship a
video engine, a credential store or a code-signing updater, so the rule here is
the same rule one step weaker:

> **Qt for everything Qt covers. Beyond it, only what is listed below. Adding to
> the list requires a written justification in the pull request and a licence
> compatible with GPL-3.0-or-later distribution. The default answer is no.**

### Qt modules used

| Need | Module |
|---|---|
| Core, containers, JSON, settings, i18n | `Qt6::Core` |
| HTTP | `Qt6::Network` (`QNetworkAccessManager`, HTTP/2) |
| Live updates | `Qt6::WebSockets` |
| Persistence | `Qt6::Sql` (`QSQLITE` driver) |
| UI | `Qt6::Quick`, `Qt6::QuickControls2`, `Qt6::QuickLayouts` |
| Vector icons | `Qt6::Svg` |
| Native menu bar, tray, file dialogs | `Qt6::Widgets` — see §7 |
| Linux desktop services | `Qt6::DBus` |
| Tests | `Qt6::Test` |
| Translation tooling | `Qt6::LinguistTools` |

### Non-Qt runtime dependencies — the whole list

> **C++23, and Qt 6.8 or newer.** `std::expected` — which
> [§3](#3-library-layout) makes the decoder's return type — is C++23, and all
> three minimum compilers (Clang 17, GCC 13, MSVC 19.38) support it. Qt 6.8 is
> the oldest version the app is built and tested against, 6.10 is what the
> packages ship (12 §6); nothing below depends on a newer feature.

| Library | Licence | Why Qt is not enough |
|---|---|---|
| **libmpv** | LGPLv2.1+ or GPLv2+, depending on the build | Qt Multimedia delegates to AVFoundation / Media Foundation / GStreamer, so HLS behaviour and adaptive-bitrate control differ per OS and are largely absent on Linux. This app's Video and Shorts modes are built on HLS ladders and a three-step source fallback ([06 §3](06-media-modes.md)); they cannot be specified against a backend that behaves differently on each platform. |
| **QtKeychain** | BSD-2-Clause | Tokens must live in the macOS Keychain, Windows Credential Manager and libsecret/KWallet. Qt has no credential API. |
| **QCoro** | MIT | Header-only C++20 coroutine adapters for `QNetworkReply`, `QFuture` and signals. It is what lets the network and store layers read like the Swift originals instead of as callback chains. Removable: every `co_await` has a `QFuture::then` equivalent, at a real cost in legibility. |
| **Sparkle** (macOS) / **WinSparkle** (Windows) | MIT | Signed, EdDSA-verified in-app updates. Rolling our own signature verification is a security defect waiting to happen; Linux needs neither, because Flatpak updates. *Not taken up:* the app only says that a newer version exists ([11 §7](11-safety-privacy-distribution.md)). |
| **OpenSSL**, only `libcrypto`, 3.0 or newer | Apache-2.0 | The Aloha Directory signs its lists with Ed25519 ([03 §10](03-auth-and-accounts.md)). Qt has no call that checks a signature, Security.framework has no Ed25519 (CryptoKit has, for Swift only), and Windows CNG documents none. `SignatureVerifier.cpp` uses it and nothing else does; TLS stays with Qt. 3.0 is the first version under a licence that goes with the GPL. Why this library and not another: [14 §6](14-open-questions.md) item 11. |

### Bundled assets

| Asset | Licence | Note |
|---|---|---|
| **Lucide** icon set | ISC | SF Symbols are Apple's and may not be redrawn or substituted pixel-for-pixel. Lucide is the closest in weight and metrics. Vendored as SVG, rendered through `QQuickImageProvider` with role-colour tinting. |
| **Inter** / **Inter Display** | OFL 1.1 | Optional bundled UI face. The default is the platform UI font; see [05 §3](05-core-ui.md). |

### Written in-tree rather than depended on

BlurHash decoding (~200 lines), the Mastodon HTML subset parser
([§5](#5-alohahtml)), the `Link` header parser, the PKCE implementation (over
`QCryptographicHash`), the mock server, the SQLite schema and migrations, the
eight image adjustments, and the text-card renderer.

### Where OpenSSL comes from

| Package | libcrypto |
|---|---|
| Flatpak | the runtime's |
| macOS | Homebrew's `openssl@4`, the one FFmpeg needs as well |
| Windows | a pinned build of 3.5 by FireDaemon (`fetch-openssl.ps1`) |
| AppImage | Ubuntu 24.04's |

A security fix in it needs a new package on the last three. On Windows somebody
has to raise the version in the script; the others take what is current when
they are built.

### The libmpv licensing trap

mpv is GPLv2+ **by default**, and so are the FFmpeg builds it usually comes
with. The app is GPL-3.0-or-later (decided 2026-12-14, when the repository was
published), so either kind may be shipped, and the packages say which:

| Package | libmpv | Licence |
|---|---|---|
| Flatpak | built by the manifest with `-Dgpl=false`, FFmpeg from the runtime | LGPL |
| macOS | Homebrew's | GPL |
| Windows | a pinned build of mpv-winbuild (`fetch-libmpv.ps1`) | GPL |
| AppImage | Ubuntu 24.04's | GPL |

Every package lists where the exact sources are (`THIRD-PARTY-SOURCES.txt`),
and Settings → About asks the loaded libraries for their licence instead of
stating one.

## 2. Targets

One CMake project, nine static libraries, one executable, one test binary per
library.

```
AlohaSocialQt/
├── CMakeLists.txt
├── CMakePresets.json           macos / windows / linux, Debug + Release
├── cmake/                      FindMpv.cmake, deployment, signing, versioning
├── libs/
│   ├── AlohaModels/            aloha::models
│   ├── AlohaHTML/              aloha::html
│   ├── AlohaNetwork/           aloha::network
│   ├── AlohaStore/             aloha::store
│   ├── AlohaMedia/             aloha::media
│   ├── AlohaIntelligence/      aloha::intelligence
│   ├── AlohaDesign/            aloha::design      (QML module Aloha.Design)
│   ├── AlohaPlatform/          aloha::platform
│   └── AlohaUI/                aloha::ui          (QML module Aloha.UI)
├── app/                        main.cpp, resources, the composition root
├── app/packaging/
│   ├── macos/                  Info.plist, entitlements, notarisation, DMG
│   ├── windows/                Inno Setup script, zip, the pinned libmpv and OpenSSL
│   └── linux/                  Flatpak manifest, .desktop, AppStream, AppImage
├── tests/                      fixtures/ (shared with the Apple repository), mock/
└── docs/                       this set
```

Application identifier `com.nextcloud.AlohaSocial` on all three platforms — the
macOS bundle identifier, the Windows AUMID, and the Flatpak/AppStream id. URL
scheme `alohasocial://`. Organisation `Nextcloud`, so `QSettings` and
`QStandardPaths` resolve consistently.

## 3. Library layout

The dependency graph is a DAG, mirrors the Apple packages one-for-one, and is
enforced in CI by a link-order assertion, not by review alone.

```
AlohaModels        ── Qt::Core
AlohaHTML          ── AlohaModels
AlohaNetwork       ── AlohaModels, Qt::Network, Qt::WebSockets
AlohaStore         ── AlohaModels, AlohaHTML, AlohaNetwork, Qt::Sql
AlohaMedia         ── AlohaModels, AlohaNetwork, Qt::Quick, libmpv
AlohaIntelligence  ── AlohaModels, AlohaNetwork
AlohaDesign        ── Qt::Quick, Qt::Svg
AlohaPlatform      ── Qt::Core, Qt::Widgets, Qt::DBus
AlohaUI            ── all of the above
```

`AlohaPlatform` has no Apple counterpart and is the most important structural
addition in this document. See [§7](#7-alohaplatform).

### `AlohaModels`

Wire types and domain types: plain structs, value semantics, no `QObject`, no Qt
GUI headers. Every entity from
[Apple 01 §3](../../Apple/docs/01-architecture.md) — `Status`, `Account`,
`MediaAttachment`, `Poll`, `Notification`, `Relationship`, `Context`,
`Instance`, `Tag`, `FilterV2`, `Conversation`, `Marker`, `Token`, `Report`,
`List`, `Card`, `ScheduledStatus`, `Preferences`, `NotificationPolicy`,
`CustomEmoji`, `Suggestion` — plus the Nextcloud extensions `Story`,
`WatchPosition`, `ContinueWatchingItem`, `PeerTubeVideo`, `PeerTubeChannel`.

No reflection-based serialisation. Each type declares:

```cpp
struct Status {
    QString id;
    // …
    static std::expected<Status, DecodeError> fromJson(const QJsonObject&);
    QJsonObject toJson() const;
};
```

`std::expected` rather than exceptions, because a decode failure is an expected
outcome on real fediverse data and must be recoverable element-by-element. The
decoding rules in [04 §2](04-data-model.md) are non-negotiable and are the whole
reason this is hand-written.

Enumerations (`Visibility`, `NotificationKind`, `AttachmentKind`, `FeedMode`,
`FilterAction`, `FilterContext`) carry an `Unknown` case holding the raw string.
`ContentClassifier` — the short/photo/video/audio/news decision from
[06 §4](06-media-modes.md) — is a free function here, with the same fixture
corpus the Apple app tests against.

### `AlohaHTML`

Mastodon status content is a restricted HTML subset. Qt's `Text.RichText` and
`QTextDocument` are both far too slow for a scrolling list, for the same reason
`NSAttributedString(html:)` was forbidden on Apple.

`AlohaHTML` is a hand-written, allocation-light parser producing a `RichText`
value:

- Supported elements: `<p>`, `<br>`, `<a>`, `<span>`, `<strong>`/`<b>`,
  `<em>`/`<i>`, `<del>`, `<code>`, `<pre>`, `<blockquote>`, `<ul>`/`<ol>`/`<li>`.
- Link classification from `class` attributes: `mention` (with `u-url mention`),
  `hashtag`, plain. Mentions and hashtags are resolved against the status's
  `mentions` and `tags` arrays so clicks route in-app rather than to a browser.
- Everything else is stripped to its text content. Entities are decoded.
- Custom emoji shortcodes (`:name:`) are resolved against `status.emojis` /
  `account.emojis`.

**The output is deliberately not a `QTextDocument`.** A `RichText` holds:

1. a **StyledText string** — the narrow subset Qt Quick's `Text` element parses
   with its own fast parser (`b`, `i`, `u`, `s`, `font color`, `a href`, `br`,
   `img src`), never `Text.RichText`;
2. a **link table** mapping each `href` to a typed `Route`
   ([05 §1](05-core-ui.md)), so `onLinkActivated` never parses a URL at click
   time;
3. a **plain-text projection**, used for search, for the store's `plain_text`
   column and for accessibility.

Custom emoji become `<img src="image://aloha-emoji/{sha1}" width="…" height="…">`
served by a `QQuickImageProvider` backed by the shared image cache. This is the
one place the StyledText subset does exactly what is needed.

*As built:* there is no `aloha-emoji` provider. The parser writes the emoji's
own address (`<img src="https://…" width="18" height="18">`, the static URL
under Reduce Motion) and `Text` fetches it through the engine's network access
manager. A shortcode is not a usable key on its own — `:blobcat:` on one server
is not `:blobcat:` on another. Display names go through the same parser, so a
name's custom emoji are drawn too.

Parsing runs on a worker thread and results are cached by content hash in an
`QCache` keyed on `(contentHash, emojiSetHash)`. A row that scrolls into view
with an uncached parse renders its plain-text projection for one frame and
upgrades. It never blocks.

### `AlohaNetwork`

- `ApiClient` — one per account, living on its own `QThread` with its own
  `QNetworkAccessManager`. HTTP/2 enabled, redirect policy
  `SameOriginRedirectPolicy`, per-account `Authorization` header injection in
  one place.
- `Endpoint` — a value describing method, path relative to the account's API
  base, query items, body and required OAuth scope, built by static factory
  functions grouped by area (`Endpoint::timelines::home(...)`,
  `Endpoint::statuses::favourite(id)`). **No string concatenation at call
  sites**, ever; the Apple app's rule, and the reason a route change is one
  edit.
- `Paginated<T>` — decoded payload plus `next`/`prev` cursors parsed from the
  `Link` header. [02 §5](02-server-api.md).
- `ApiError` — a closed variant: `Transport`, `Http{status, serverMessage}`,
  `Decode`, `Cancelled`, `RateLimited{retryAfter}`, `Unauthorised`.
- `RateLimiter` — reads `X-RateLimit-*` where present, otherwise a per-host token
  bucket shared across accounts on the same host.
- `ServerProbe` — API-base discovery and capability detection
  ([03 §2](03-auth-and-accounts.md), [02 §4](02-server-api.md)).
- `StreamingClient` — the `QWebSocket` live path ([08 §4](08-notifications-sync.md)).

Every call returns `QCoro::Task<std::expected<T, ApiError>>`. Cancellation is a
`QCoro` cancellation token wired to the reply's `abort()`.

### `AlohaStore`

SQLite, one file per installation, all accounts in it, `accountID` on every row.

- `Database` — owns the connection pool: one write connection on a dedicated
  thread, N read connections. `PRAGMA journal_mode=WAL`, `synchronous=NORMAL`,
  `foreign_keys=ON`, `busy_timeout=5000`.
- Repositories (`TimelineRepository`, `AccountRepository`, `NotificationRepository`,
  `DraftRepository`, …) are the only things that issue SQL. Views never do.
- Depends on `AlohaHTML` because the plain-text projection stored on `status` is
  derived at write time. Deriving it anywhere else would mean two parsers that
  can disagree — the Apple app's reasoning, unchanged.
- `SyncEngine` — the streaming/polling coordinator, [08](08-notifications-sync.md).
- Writes happen on the write thread; reads for the UI go through models that
  fetch small pages on a worker and hand rows to the main thread.

Schema and migrations: [04 §3](04-data-model.md) and [04 §5](04-data-model.md).

### `AlohaMedia`

- `ImageLoader` — a worker-thread service. Two-tier cache: `QCache` in memory
  keyed by `(url, targetSize)`, and a disk cache under
  `QStandardPaths::CacheLocation` with LRU eviction and a hard ceiling (default
  512 MB, configurable). Downsamples at decode time with
  `QImageReader::setScaledSize`, which for JPEG performs a DCT-scaled decode and
  never allocates the full bitmap. Full-size images are never held for list
  cells.
- `BlurHashDecoder` — in-tree, renders the `blurhash` field as the placeholder.
- `MpvPlayer` — a `QQuickRhiItem` subclass wrapping one `mpv_handle` and one
  `mpv_render_context`. Properties and commands are exposed to QML as
  `Q_PROPERTY`/`Q_INVOKABLE`; mpv events arrive on a wakeup callback and are
  marshalled to the object's thread with a queued connection.
- `PlayerPool` — at most 3 live `MpvPlayer` instances, the Apple
  `VideoPlayerCoordinator`'s budget and for the same reason. Handles HLS vs
  progressive selection, the three-step source ladder, preloading, and watch
  position reporting.
- `AudioPlayer` — a single `mpv_handle` in audio-only mode, driving the system
  media controls through `AlohaPlatform` ([09 §6](09-platforms-integrations.md)).
- `MediaUploader` — multipart upload with progress on a dedicated
  `QNetworkAccessManager`, concurrency capped at 2, resumable across app
  restarts via the draft's stored upload state.

### `AlohaIntelligence`

Reduced to one thing: **server-side translation**
(`POST /api/v1/statuses/{nid}/translate` plus the language-pair list). The
library survives as a named boundary so the Apple app's document 10 still maps
onto something, and so a future provider has an obvious home. See
[10](10-ai-features.md).

### `AlohaDesign`

A QML module (`Aloha.Design`) plus a small C++ backing type. Tokens and
primitives, no business logic: colour roles, the type scale, spacing, radii,
elevation, icon name constants, animation curves, and the theme engine. Light
and dark are both first-class, and every role has an increased-contrast variant.
[05 §3](05-core-ui.md).

### `AlohaUI`

A QML module (`Aloha.UI`) plus its C++ view models. Organised by feature
directory — `Timeline/`, `Thread/`, `Profile/`, `Composer/`, `Shorts/`,
`Photos/`, `Video/`, `Settings/` — each holding its QML, its view models and its
helpers, mirroring [05](05-core-ui.md) and [06](06-media-modes.md).

Every list is a C++ `QAbstractListModel` consumed by a QML `ListView` or
`GridView` with `reuseItems: true`. **No QML `ListModel`, no JavaScript arrays
driving a view, anywhere.** A model that recomputes its whole contents is the
Qt equivalent of the `ForEach`-over-a-recomputed-array that the Apple document
forbids, and it produces the same dropped frames.

*As built* (Batch 3): a list that refreshes from the cache — My Feed and the
media modes — goes through `TimelineModel::setEntries`, which tells the view
what was inserted, removed or changed instead of resetting, so a refresh keeps
the reader's place (`ListView` holds the rows in view when rows arrive above
them). `setStatuses` still resets, for a list that is replaced wholesale. The
session also owns `AnnouncementsModel` (G17); `FeedController` owns a mode's
source (G12); `SettingsController` holds the per-account feed choices (G83)
and Show boosts / Show replies / Hold new posts (G16, G14).

## 4. State, threads and observability

Swift's actors and `@Observable` map onto Qt as follows, and the mapping is
part of the contract:

| Apple | Here |
|---|---|
| `@MainActor` by default | Everything lives on the GUI thread unless a rule below says otherwise. |
| `actor APIClient` | A `QObject` moved to a dedicated `QThread`; all entry points are `QCoro::Task` or queued slots. |
| `ModelActor` writes | The single SQLite write connection on the store thread. |
| `@Observable` view model | `QObject` with `Q_PROPERTY(... NOTIFY ...)`. One `emit`, one binding update. |
| `async`/`await` | `co_await` over `QCoro::Task`. No nested lambdas, no `QEventLoop::exec()` in a function body. |
| `Sendable` | Types crossing a thread boundary are value types registered with `qRegisterMetaType`, or `std::shared_ptr<const T>`. Never a bare pointer to a mutable object. |

Rules:

1. **The GUI thread does no I/O and no parsing.** Network, SQL, image decode,
   HTML parse, blurhash and classification all run elsewhere. The one exception
   is a synchronous read of a value already in memory.
2. **One `AppEnvironment`**, a `QObject` registered as a QML singleton, is the
   composition root. It owns the account list, the active account, each
   account's `ServerCapabilities`, the theme and the settings store, and is the
   only global.
3. **Per-account services are created and destroyed with the account.** A
   signed-out account leaves no live object, no cached bytes and no thread.
4. **No `Q_GLOBAL_STATIC` singletons** beyond `AppEnvironment` and the QML
   engine's own. Dependencies are constructor-injected in C++ and exposed to QML
   through `AppEnvironment` properties.
5. **No blocking waits on the GUI thread.** `QCoro` makes this easy to violate
   accidentally; a debug build asserts on `QEventLoop::exec()` below the top
   level.

## 5. Navigation

- A typed, serialisable `Route` variant — `Timeline{mode, source}`,
  `Status{accountId, statusId}`, `Profile{accountId, handle}`, `Tag{name}`,
  `Search{query}`, `Compose{prefill}`, `Settings{section}` — exactly the Apple
  app's enum, expressed as `std::variant` with `toJson`/`fromJson`.
- A `NavigationStack` QML type per column holds `Route` values. State
  restoration writes the stack to `QSettings` on close and replays it on launch.
- **Multiple windows** on every platform, not only macOS: each window owns its
  own stack, and `New Window` opens on the current route. Window geometry, the
  open route and the sidebar state persist per window.
- `RouteResolver` is the one place any link is parsed: the `alohasocial://`
  scheme, a pasted fediverse URL, a command-line argument, a D-Bus call, a
  notification activation, a tray action. Every entry point produces a `Route`
  and goes through it. [09 §9](09-platforms-integrations.md).

## 6. Error and offline philosophy

Unchanged from [Apple 01 §6](../../Apple/docs/01-architecture.md), and worth
restating because it is the app's temperament:

- Every screen renders from cache first, then refreshes. No spinner where cached
  content exists.
- A failed refresh over cached content is a non-modal inline banner, never a
  dialog, never a cleared list.
- A failed action is optimistic in the UI and rolled back with an explanation.
- Offline is a first-class state, not an error: cached timelines, cached media,
  drafts queued for send, a queue that drains on `QNetworkInformation`
  reporting reachability — on the signal, not on a timer.

## 7. `AlohaPlatform`

The single most important structural rule in this document:

> **`#ifdef Q_OS_MACOS`, `#ifdef Q_OS_WIN` and `#ifdef Q_OS_LINUX` appear in
> `libs/AlohaPlatform` and nowhere else. Objective-C++ (`.mm`) and C++/WinRT
> appear in `libs/AlohaPlatform` and nowhere else.**

Everything above it programs against pure-virtual interfaces:

```cpp
class NotificationService {           // macOS UNUserNotificationCenter
public:                               // Windows WinRT ToastNotification
    virtual ~NotificationService();   // Linux org.freedesktop.Notifications
    virtual bool supportsActions() const = 0;
    virtual void post(const DesktopNotification&) = 0;
    virtual void withdraw(const QString& key) = 0;
};
```

The interfaces, and their per-OS implementations:

| Interface | macOS | Windows | Linux |
|---|---|---|---|
| `NotificationService` | `UNUserNotificationCenter` (.mm) | WinRT `ToastNotification` | `org.freedesktop.Notifications` over QtDBus |
| `NowPlayingService` | `MPNowPlayingInfoCenter` (.mm) | `SystemMediaTransportControls` | MPRIS 2 over QtDBus |
| `TrayService` | `NSStatusItem` via `QSystemTrayIcon` | `QSystemTrayIcon` | `QSystemTrayIcon` + StatusNotifierItem |
| `MenuBarService` | `QMenuBar` (native) | in-window QML `MenuBar` | in-window QML `MenuBar`, or global menu over DBusMenu |
| `TaskbarProgress` | `NSDockTile` (.mm) | `ITaskbarList3` | `com.canonical.Unity.LauncherEntry` |
| `CredentialStore` | Keychain, Security.framework (.mm) | Credential Manager, `wincred.h` | Secret Service over QtDBus (GNOME Keyring, KDE Wallet, KeePassXC) |
| `GlobalHotkey` | `RegisterEventHotKey` (.mm) | `RegisterHotKey` | X11 `XGrabKey`; Wayland: a portal where present, otherwise unavailable and the setting says so |
| `UpdateChecker` (in `AlohaUI`) | says that a newer version exists, everywhere the same | same | same; compiled out of the Flatpak |
| `FileHandlerRegistration` | `Info.plist` `CFBundleDocumentTypes` | registry / MSIX manifest | `.desktop` MimeType |
| `AutostartService` | `SMAppService` (.mm) | registry Run key | XDG autostart `.desktop` |
| `SystemTextScale` | none (returns 1.0) | `UISettings.TextScaleFactor` | `org.gnome.desktop.interface text-scaling-factor` / Qt font DPI |
| `DesktopClientConfig` | reads Nextcloud Desktop's `nextcloud.cfg` | same | same |
| `SignatureVerifier` | Ed25519 with OpenSSL, for the Aloha Directory's lists | same | same |

*As built,* of these `CredentialStore` and the menu bar (`MenuBar`,
`ActionTable`) exist, plus `WindowChrome` and `ShareService` — the share sheet
behind a post's Share… item: `NSSharingServicePicker` on macOS, the null
implementation elsewhere (Windows' `DataTransferManager` is not written yet).

Batch 4 added four, each a `QObject` (or plain class) with a `create()` that
picks the platform's implementation and a null one beside it:

| Interface | macOS | Windows | Linux |
|---|---|---|---|
| `NotificationService` | `UNUserNotificationCenter` (.mm), only inside a bundle | a WinRT toast for the installed app, `QSystemTrayIcon::showMessage` for a copy from the zip | `org.freedesktop.Notifications` over QtDBus, the tray where no daemon answers |
| `TrayService` | `QSystemTrayIcon` (an `NSStatusItem`, template icon) | `QSystemTrayIcon` | `QSystemTrayIcon` |
| `BadgeService` (the table's `TaskbarProgress`, badge only) | `NSDockTile.badgeLabel` and `QMenu::setAsDockMenu` (.mm) | `ITaskbarList3::SetOverlayIcon` | `com.canonical.Unity.LauncherEntry` |
| `AutostartService` | `SMAppService.mainAppService` (.mm) | the `Run` key, through `QSettings` | an XDG autostart `.desktop` |

CI compiles all of them ([12 §6](12-conventions-quality.md)). `XdgAutostart` and `RegistryAutostart` are plain writers built on
every platform, so the tests check the file and the value anywhere.
`AlohaUI::DesktopController` (`desktop` in QML) is the only user of all four,
and the tests give it fakes.

Every interface has a **null implementation** that compiles and does nothing, so
the app runs on a platform where a service is unavailable — a Wayland session
with no hotkey portal, a Linux desktop with no tray — and the corresponding
setting is shown disabled with the reason, never as a broken control.

`QApplication` from `Qt6::Widgets` is used rather than `QGuiApplication`,
**solely** so that `QMenuBar` produces a real macOS menu bar, `QSystemTrayIcon`
works, and the native file dialogs are the system's. No `QWidget` is ever shown.
This is a deliberate 3 MB of linkage bought for three things Qt Quick cannot do
on its own.

## 8. Rendering backend

`QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL)` is set before the
application object is constructed, on all three platforms.

This is forced by libmpv: `mpv_render_context` offers `OPENGL` and `SW` render
APIs, and the OpenGL path is the only hardware one available uniformly. Metal
on macOS and D3D11 on Windows would each be faster for the scene graph, and
neither can host an mpv render context today.

Consequences, accepted:

- macOS runs Qt Quick on CGL rather than Metal. Measured against the budgets in
  [12 §8](12-conventions-quality.md) this is adequate; it is re-measured every
  release.
- Windows uses WGL desktop OpenGL from the graphics driver. Qt can load an
  alternative OpenGL library such as `opengl32sw.dll`; its ARM64 SDK does not
  ship that fallback. Windows ARM64 therefore requires a compatible OpenGL
  driver. The hosted ARM64 CI VM uses an external, version- and hash-pinned
  Mesa llvmpipe library only for the package startup smoke test. No Mesa DLL
  is added to the release archive or installer. The package's actual OpenGL
  backend is retained; physical-device graphics and playback remain unverified.
- A future fallback using `QSGRendererInterface::Software` and
  `MPV_RENDER_API_TYPE_SW` could support machines with no usable GL context.
  It is not implemented today.

**This is the highest-risk decision in the specification** and the first thing
Phase 0 proves. See [13 Phase 0](13-implementation-plan.md) and
[14 §3](14-open-questions.md).

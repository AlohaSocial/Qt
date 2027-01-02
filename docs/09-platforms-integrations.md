# 09 — Platforms and system integrations

Everything here is reached through `AlohaPlatform`'s interfaces
([01 §7](01-architecture.md)). Every one has a null implementation, so the app
runs where a service is missing and the corresponding setting is shown disabled
with the reason rather than as a broken control.

## 1. macOS

Minimum 15.0, Apple Silicon only (arm64), hardened runtime, notarised.

- **Native menu bar** via `QMenuBar` — the full menu set in
  [05 §9](05-core-ui.md), with standard menu roles set explicitly so About,
  Settings, Services, Hide and Quit land in the application menu in every
  language.
- **Unified title bar**: the toolbar merges into the title area
  (`NSWindow` `titlebarAppearsTransparent` and `.unifiedCompact`), the sidebar
  gets `NSVisualEffectView`-weight vibrancy behind it.
- **Multiple windows**, `⌘N`, full window restoration, the Window menu listing
  them, and the standard `⌘\`` cycle.
- **Menu bar extra** (optional, off by default): the tray presence in §4,
  rendered as an `NSStatusItem` with a template image so it follows the menu
  bar's appearance.
- **Dock**: badge with the unread group count, dock menu (New Post, the account
  list, Recent windows), and `NSDockTile` progress during a media upload.
  *As built:* the badge and a Dock menu of New Post and Activities (§4).
- **Services menu**: "Post to Aloha Social" for selected text and images,
  declared in `Info.plist` as `NSServices` and handled through `RouteResolver`.
- **Now Playing** for Audio mode via `MPNowPlayingInfoCenter` and
  `MPRemoteCommandCenter`, so the Control Centre widget and the media keys work.
- **Sandboxed.** Entitlements: `com.apple.security.network.client`,
  `files.user-selected.read-write`, `device.camera`, `device.audio-input`. No
  `network.server` entitlement is needed for the OAuth loopback listener, which
  binds `127.0.0.1` — verified in testing, and noted here because it looks like
  it should.
- **Not** `aps-environment`. There is no push here; see
  [08 §6](08-notifications-sync.md).

## 2. Windows

Minimum Windows 11 22H2.

- **In-window menu bar** under the title bar, from the same shortcut table.
- **Mica** backdrop behind the chrome where the compositor provides it
  (`DwmSetWindowAttribute` with `DWMSBT_MAINWINDOW`), falling back to a solid
  surface. Content never sits on Mica.
- **Native caption buttons** and snap-layout support, which means the maximise
  button must be a real caption button and not a drawn one — the snap flyout
  hit-tests the system button.
- **AUMID** `com.nextcloud.AlohaSocial`, set with
  `SetCurrentProcessExplicitAppUserModelID` at startup and matched by the
  installer's Start Menu shortcut. Without it, toasts do not appear and taskbar
  pinning behaves oddly, and both failures are silent.
- **Toast notifications** with actions and inline reply.
- **Taskbar**: overlay icon for the unread badge, `ITaskbarList3::SetProgressValue`
  during uploads, and a jump list (New Post, the account list).
- **System Media Transport Controls** for Audio mode, so the media keys and the
  volume flyout work.
- **`alohasocial://` links**, registered by the installer. File associations
  are not.

*As built:* toasts (`NotificationService_win.cpp`) and the media controls
(`NowPlayingService_win.cpp`) are plain C++/WinRT, compiled in CI. The jump
list and the upload progress are not written.

- **Single instance** via a named mutex; a second launch forwards its
  command-line to the first over a local socket and exits.

## 3. Linux

The Flatpak runs on any distribution, the AppImage from glibc 2.39. X11 and Wayland, with Wayland the
default where the session offers it.

- **In-window menu bar**, exported over DBusMenu (`com.canonical.dbusmenu`)
  where a global-menu shell is present, so Unity, KDE's global menu and
  GNOME extensions get a real menu bar.
- **Client-side decorations** with a header bar at Adwaita weight, and
  server-side decorations honoured where the compositor insists on them
  (`Qt::FramelessWindowHint` is not forced).
- **Notifications** over `org.freedesktop.Notifications`, with the daemon's
  capabilities queried once at startup — actions and inline reply are offered
  only where advertised. In the sandbox, notifications go through the XDG
  Notification portal instead. Reply opens the conversation when inline text
  is not provided, and refusal never falls back to the host daemon.
- **Tray** via `QSystemTrayIcon`, which Qt implements over StatusNotifierItem
  where available. GNOME without an extension has no tray at all: the app
  detects the absence, tells the person once in Settings → Desktop, and hides
  the tray settings rather than offering a control that does nothing.
- **MPRIS 2** (`org.mpris.MediaPlayer2.com.nextcloud.AlohaSocial`) for Audio mode — the full
  `Player` interface including `Metadata`, `PlaybackStatus`, seek and the
  transport methods, so every desktop's media applet and every media-key daemon
  works without a special case.
- **Portals** where sandboxed: `org.freedesktop.portal.FileChooser` for the file
  dialogs, `…​.OpenURI` for links, `…​.Background` for autostart,
  `…​.Settings` for the colour scheme. Qt routes most of these automatically
  through its XDG portal platform theme; the ones it does not are in
  `AlohaPlatform`.
- **Wayland limitations, stated rather than worked around**: no global hotkey
  without the (not yet widely available) GlobalShortcuts portal, and no window
  positioning. Both settings are shown disabled with the reason. The app does
  not fall back to X11 to get them.
- **Single instance** via a `QLocalServer` under `$XDG_RUNTIME_DIR`.
- **`.desktop` and AppStream metadata** shipped and validated in CI, with
  `MimeType` for the image and video types the composer accepts, and
  `x-scheme-handler/alohasocial` plus `x-scheme-handler/web+ap`.

## 4. The tray presence

The desktop's answer to widgets, the dock badge and Live Activities, all three
of which are Apple-only. Off by default on macOS (where the dock already
carries the badge), on by default on Windows and Linux.

The icon shows the unread group count as a badge. Clicking it opens a
**popover**, not a menu: a real QML panel, 380 px wide, showing

- the account switcher at the top,
- the notifications list — the same model and the same delegates as the main
  window's, so there is one notification surface and not two that can disagree
  ([05 §7](05-core-ui.md)),
- any upload in progress, with per-file progress and a cancel,
- and a compose field at the bottom that opens the full composer on focus.

Right-clicking gives a plain menu: New Post, Open Aloha Social, the per-account
unread counts, Pause notifications for an hour, Quit.

**Close to tray** is a setting, default on for Windows and Linux and absent on
macOS, where closing the last window is expected to leave the app running
anyway. The first time a window is closed with the setting on, the app says
where it went — once, and never again.

*As built* (Batch 4, G66; `TrayService`, `DesktopController`, `TrayPopover.qml`):
- The icon is a drawn five-petal flower — a template image on macOS, the
  brand's warm colour elsewhere — with a small dot while anything is unread
  and "Aloha Social, 3 unread" as its tooltip. Off by default on macOS, on
  elsewhere; hidden, with a sentence in Settings → Desktop, where the desktop
  has no tray.
- A click opens the popover, normally 380 logical px, beside the icon and kept on its screen. On Windows the cursor monitor takes precedence over a stale tray rectangle; the native window is assigned that monitor before its position is applied. The available work area bounds the panel, and its content scrolls if necessary:
  "Activities" with the unread count and the account's handle, New Post, the
  newest six activities (the same model and `NotificationRow`), Apple's
  "What's happening?" field that opens the composer, then All Activities and
  Direct messages, and a "⋯" menu with the pause and Quit (on macOS the icon
  has no right-click menu, because an `NSStatusItem` with a menu never sends
  the click the popover needs). It closes when it loses focus. Not built: the
  account switcher (several accounts exist since G04, but the popover shows the active one only), uploads in progress.
- The right-click menu (Windows, Linux): New Post · Open Aloha Social · "3
  unread activities" (opens Activities) · Pause Notifications for an Hour /
  Resume Notifications · Quit Aloha Social.
- **Close to tray** (Windows, Linux; on by default, and only while the icon is
  shown): closing the window hides it, and the first time the tray says "Aloha
  Social is still running". On macOS closing the window always hides it, as
  Apple's app does, and a click on the Dock icon brings it back; Quit is ⌘Q.
  Qt's quit-on-last-window is off everywhere: Main.qml decides.
- The Dock menu (macOS): New Post, Activities. The Dock badge and the taskbar
  overlay show the unread count (99+ above 99). Not built: the account list in
  the Dock menu, upload progress on the Dock tile or taskbar, the jump list.
- Unverified: none of this has been seen on a real screen — the popover and
  the settings were rendered offscreen; the native status item, the Dock
  badge, the Windows and Linux trays have not been run.

## 5. Autostart

`AlohaPlatform::AutostartService`: `SMAppService` on macOS, the `Run` registry
key on Windows, an XDG autostart `.desktop` (or the Background portal in a
Flatpak) on Linux.

Off by default. The setting's description says plainly what it buys — "Aloha
Social will start when you log in, so notifications arrive all day" — because
that is the only reason to want it, and a person who does not want notifications
all day should not turn it on. Starting at login starts the app **to the tray**,
without a window, unless the person has chosen otherwise.

*As built* (Batch 4, G116): Settings → Desktop → **Open at login**, with
Apple's words ("Aloha Social starts when you log in, so notifications arrive
without opening it first."). macOS registers the app with
`SMAppService.mainAppService` — only an installed `.app` can be one; a pending
approval shows "Allow Aloha Social in Login Items to finish." and "Open Login
Items…". macOS gives no way to tell a login launch from another, so the window
opens as usual there. Windows writes `"…\alohasocial.exe" --background` under
`HKCU\…\CurrentVersion\Run\AlohaSocial`; Linux writes
`~/.config/autostart/com.nextcloud.AlohaSocial.desktop` with the same argument
(the AppImage's path when run from one). `--background` starts with no window
when the tray icon is shown. In a Flatpak the Background portal is asked
instead, and the setting shows its answer. Nothing was registered on the developer's Mac: the tests check
the file and the registry value in a temporary directory.

## 6. System media integration

`AlohaPlatform::NowPlayingService`, driven by `AudioPlayer`
([06 §7](06-media-modes.md)).

| | macOS | Windows | Linux |
|---|---|---|---|
| Metadata | `MPNowPlayingInfoCenter` | `SystemMediaTransportControls.DisplayUpdater` | MPRIS `Metadata` |
| Transport | `MPRemoteCommandCenter` | `ButtonPressed` | MPRIS `Player` methods |
| Position | `MPNowPlayingInfoPropertyElapsedPlaybackTime` | `SMTCTimelineProperties` | MPRIS `Position` + `Seeked` |

Title from the status body's first line, artist from the author, artwork from
the attachment preview or the author's avatar, delivered as a file path or a
stream depending on what the platform wants. Hardware media keys work through
the same interface, and a setting turns the whole thing off for a person who
does not want this app answering their play button.

Video playback does **not** register as Now Playing — a video with a window is
not the thing a media key should control, and registering it would make Aloha
Social steal the play button from a music player during a 40-second clip.

## 7. Sharing in and out

The Apple share extension has no cross-platform analogue. Four things replace
it, and together they cover what it did:

1. **File handler registration.** The app registers as an opener for the image
   and video MIME types the composer accepts, so "Open with → Aloha Social"
   from any file manager opens a composer with the files attached.
   `CFBundleDocumentTypes` on macOS, the MSIX manifest or registry on Windows,
   `MimeType` in the `.desktop` on Linux.
2. **Drag and drop**, into the composer and onto the app's dock/taskbar icon or
   its window. Dropping onto a closed app's icon launches it into a composer.
3. **Clipboard**, with `Ctrl/⌘V` in the composer taking text, image data, file
   URLs and HTML.
4. **A global compose hotkey**, default unset, configurable in
   Settings → Desktop. `RegisterEventHotKey` on macOS, `RegisterHotKey` on
   Windows, `XGrabKey` on X11, the GlobalShortcuts portal on Wayland where
   present and unavailable-with-a-reason where not.

Sharing **out** is `Copy Link`, `Open in Browser`, and the platform share sheet
where one exists — `NSSharingServicePicker` on macOS, the Windows share charm
via `DataTransferManager`, and on Linux nothing, because there is nothing.
Where there is no share sheet the menu item is absent, not disabled.

*As built:* a post's menu has Share… on macOS only (`platform::ShareService`,
`NSSharingServicePicker`, anchored at the menu's button); the Windows
`DataTransferManager` implementation is not written, so Windows has no Share…
yet, like Linux. Copy link to post, Copy text and Open in browser are on every
platform, and so is "Links in this post", which opens or copies each web link a
post holds.

## 8. Scripting and automation

The Apple app has App Intents and Shortcuts. Two things replace them, and both
are simpler than what they replace.

### A command-line interface

The same binary, with arguments. A second invocation forwards to the running
instance and exits ([§1–3](#1-macos), single instance).

```
aloha-social --compose "text"  [--visibility public|unlisted|private|direct]
                               [--attach FILE]... [--account HANDLE]
aloha-social --open URL                 # any fediverse URL, resolved per §9
aloha-social --timeline MODE[:SOURCE]
aloha-social --search QUERY
aloha-social --quit
```

Every one produces a `Route` and goes through `RouteResolver`. This is what
makes the app scriptable from a shell, from a window manager keybinding, from
Automator, from AutoHotkey, and from anything else that can run a program.

### A D-Bus interface (Linux)

`com.nextcloud.AlohaSocial` on the session bus, with `org.freedesktop.Application`
(`Activate`, `Open`, `ActivateAction`) so desktop actions work, plus a small
`Compose`/`OpenRoute`/`UnreadCount` interface on the same names as the CLI.

On macOS an AppleScript dictionary would be the equivalent and is **not** in
1.0: the CLI covers the same ground, and a scripting dictionary is a surface
that has to be maintained forever. Noted in [14 §2](14-open-questions.md).

## 9. Links and routing

Unchanged in philosophy from
[Apple 09 §10](../../Apple/docs/09-platforms-integrations.md), and the central
rule is the one that matters most in a fediverse client:

> **Any fediverse URL opened from anywhere is resolved through
> `GET /api/v2/search?q={url}&resolve=true` on the active account's server**, so
> a remote post opens with the reading account's relationship state and action
> buttons that work. This is the single most valuable link behaviour in a client
> of this kind and it must be the default.

- Custom scheme `alohasocial://`, registered on all three platforms:
  ```
  alohasocial://oauth-callback?code=…&state=…     (fallback; see 03 §4)
  alohasocial://timeline/{mode}/{source}
  alohasocial://status/{accountID}/{statusID}
  alohasocial://profile/{accountID}/{handle}
  alohasocial://tag/{name}
  alohasocial://compose?text=…&visibility=…&in_reply_to=…
  alohasocial://search?q=…
  ```
- `web+ap://` is also registered, which is the fediverse's own proposed scheme
  and which some servers emit.
- The app associates with **no web domain**. It cannot claim other people's
  domains, and it does not try.
- Where resolution fails, the URL opens in the browser.
- In-app links to `@handle@host` and `#tag` route internally, resolved against
  the status's `mentions`/`tags` arrays first and `/api/v2/search` second.
- `RouteResolver` is the one place any of this is parsed. Scheme, CLI argument,
  D-Bus call, notification activation, tray action, drag-and-drop, clipboard —
  every entry point produces a `Route` and goes through it.

**As built.** Links in posts, bios and profile fields, the Post menu's Open in
Browser and File → Open Link… are routed; the custom schemes, `web+ap://`, the
CLI and D-Bus entry points are not built yet (G08), and neither is a
`RouteResolver` type.

- `LinkRouter` (`libs/AlohaUI`) decides from the URL alone whether a link is
  worth a lookup: only `https`, not a handful of well-known non-fediverse
  sites, not a path ending in a file extension, and only these shapes, after
  stripping Nextcloud Social's `/index.php/apps/social/` or `/apps/social/`:
  `/@name`, `/users/name` (profiles); `/@name/id`, `/users/name/statuses/id`,
  `/notice/id`, `/objects/id`, `/notes/id`, `/w/id`, `/p/user/id`,
  `/videos/watch/id` (posts); `/tags/name`.
- Anything else, and any link while nobody is signed in, goes straight to the
  browser through `QDesktopServices`.
- A post or profile shape is looked up with
  `GET /api/v2/search?q={url}&resolve=true&limit=5` while a toast says
  "Opening in Aloha Social…". A status or account whose `url`/`uri` is the
  link wins; otherwise a single answer of the kind the shape promises is
  accepted, unless it is a post that merely quotes the address. No answer in
  four seconds, or no match, opens the browser.
- A `/tags/name` page opens the tag in the app only on the reader's own
  server; on another host it may be any website's tag page.
- **Open Link…** (`Ctrl/⌘L`) takes a pasted address or a handle
  (`@name@server`), looks it up with `limit=1`, opens the first post or else
  the first profile, and says "Your server could not find a post or a profile
  at that address." when there is neither. It never opens a browser.

## 10. What is not here

For completeness, and so that nobody spends a week looking for it: there is no
widget, no Shortcut, no Handoff, no Spotlight index, no Live Activity, no share
extension, no watch app, no TV app and no push. Each is an Apple platform
feature with no worthwhile counterpart on these three, and each is accounted for
in [00 §7](00-overview.md) with what took its place.

## As built — Batch 12

- **Packaging.** `app/packaging`: icons (hicolor PNG and SVG, symbolic SVG,
  .icns, .ico), `Info.plist.in` (alohasocial:// scheme, media document
  types, NSServices), the Windows resource, the `.desktop` file with a
  "New post" action and MimeType, AppStream metainfo; `LICENSES/` and
  `ACKNOWLEDGEMENTS.md` installed beside the app. The desktop file name and,
  on Windows, the AppUserModelID are set at start.
- **One instance (G08).** `SingleInstance` (a per-user `QLocalServer`): a
  second launch hands its arguments over and exits. `RouteResolver` reads
  them: `--compose [text]`, `--open <url>`, `--mode N`, `alohasocial://`
  `compose?text=&url=`, `tag/<name>`, `profile/@who@where`, `post/<url>`,
  `settings`, web links and media files. macOS `QFileOpenEvent`s take the
  same path. Tested in `tst_AlohaRouteResolver`.
- **New post from anywhere (G115).** `GlobalShortcut`: Carbon
  `RegisterEventHotKey` (⌃⌥N) on macOS, `RegisterHotKey` (Ctrl+Alt+N) on
  Windows, the XDG GlobalShortcuts portal on Linux (Plasma 6, GNOME 48+,
  where the desktop confirms the key). Off by default (Settings → Desktop).
  macOS Services → "Post to Aloha Social" sends selected text to the
  composer. The Linux and Windows backends have not been compiled here.
- **Images on disk (G84).** The QML engine's network access goes through a
  `QNetworkDiskCache` (300 MB) in the cache location.
- **Languages (G108).** The system language's catalog and Qt's own are
  installed at start (`ALOHA_LANG` overrides it); every window mirrors for
  right-to-left layouts.

# 05 — Core UI

## 1. Structure

Six modes, one layout, three chromes.

Every window is a **three-column split**: sidebar, content, detail. There is no
compact variant — a desktop window narrower than the two-column threshold
collapses the detail column into a pushed stack within content, and narrower
still hides the sidebar behind a toggle, but the phone's tab bar has no
counterpart here and is not built.
*As built:* the detail column stands beside the content from 1000 px on. Below
that a thread, a profile or a saved feed takes the content's place, with a Back
button; Esc, Alt+Left and the menu's Back do the same. Below 700 px a button in
the toolbar opens the sidebar over the window.

- **Sidebar**: the modes, with Search as a row among them rather than a field
  at the top; then Direct messages and Discover; then Lists, My interests and
  Subscriptions; the account drawer at the bottom.
- **Account drawer**: My profile, **Activities**, Follow requests, Liked posts,
  Bookmarks, Archived posts, Statistics, Blocking, Settings, and the other
  accounts to switch to.

  Activities lives here rather than in the sidebar above: the sidebar is feeds —
  things to read — and Activities is about you, like everything else in the
  drawer. It is the one row that answers "what happened to me", so it sits
  directly under the profile it happened to. ([Apple 05 §1](../../Apple/docs/05-core-ui.md).)
- **Content**: the selected timeline.
- **Detail**: the selected status's thread, a profile, or the media viewer.

*As built* (Batch 3, G83/G23): the sidebar lists My Feed, Activities, Photos,
Videos, Shorts, News, Search, Direct messages and Lists. The feeds among them
(My Feed, Photos, Videos, Shorts, and News where the server can pick it out)
are chosen per account in Settings → Feeds; the last one cannot be switched
off, and switching off the one on screen moves to the first left. Audio is not
listed until it plays (G22). Mode ids stay fixed (News is 9) for `--mode`.

*As built* (Batch 5, G05/G57): the sidebar's **Saved** section (Bookmarks,
Favourites) is gone — Saved is a tab of My profile, as on the web and in the
Apple app. The account row at the bottom is the account menu: My profile,
Follow requests, Your lists, Settings…, every account (the one showing
ticked, an expired one marked, with "Sign in again as …"), Add account… and
Sign out…. Settings has no row of its own above it. Blocked and muted waits
for G92.

**Windows are first-class on all three platforms.** `Ctrl/⌘N` opens a new window
on the current route, `Ctrl/⌘⇧N` a new composer window. Each window has its own
navigation stacks, its own active account, and its own restored geometry. The
Apple app gave this to the Mac alone; there is no reason Windows and Linux
should not have it.

Navigation state is a serialisable `Route` per column
([01 §5](01-architecture.md)), which gives state restoration and deep-linking
from one mechanism.

## 2. The three chromes

The decision this document turns on: **the content layer is identical
everywhere; the chrome follows local convention.**

What "content layer" means, precisely: the timeline row, the thread, profiles,
notifications, search, all six modes, the composer, the media viewer, settings
panes. One QML tree, no platform branching, no per-OS visual variants. A
screenshot of a timeline taken on Windows and one taken on macOS differ only in
their fonts and their scrollbars.

What "chrome" means: the window frame, the menu bar, the sidebar's styling and
selection treatment, the toolbar, the shape and weight of buttons and fields,
the scrollbar, focus rings, and the modifier key in every shortcut.

```
Shell.qml
├── chrome: Loader → MacChrome.qml | WindowsChrome.qml | LinuxChrome.qml
│     · window frame, menu bar, toolbar, sidebar styling, control style
└── content: ContentLayer.qml              ← identical on all three
      · Sidebar, TimelineView, DetailStack, Composer, MediaViewer
```

`Aloha.Design` exposes a `Chrome` singleton whose values the chrome loader sets
once at startup: `Chrome.controlStyle`, `Chrome.cornerRadius`,
`Chrome.sidebarSelection`, `Chrome.primaryModifier`, `Chrome.titleBarStyle`,
`Chrome.scrollBarPolicy`, `Chrome.focusRing`. The content layer reads them and
never asks which OS it is on.

| | macOS | Windows | Linux |
|---|---|---|---|
| Window frame | System translucent title bar with the title hidden; content below it | Mica backdrop where composited; system caption buttons | CSD with a GTK/Adwaita-weight header bar; SSD honoured where the compositor insists |
| Menu bar | **Native**, via `QMenuBar` — the full menu set in §9 | In-window QML `MenuBar` under the title bar | In-window QML `MenuBar`; exported over DBusMenu where a global menu exists |
 Fluent pill with the 3 px leading accent bar | Adwaita/Breeze flat fill, square-ish corners |
| Control style | `QtQuick.Controls.macOS` metrics; 6 px radii | Fluent metrics; 4 px radii | Adwaita metrics; 6 px radii, flatter |
| Scrollbars | Overlay, fade out | Overlay by default, expand on hover | Overlay, with a setting for always-visible |
| Primary modifier | `⌘` | `Ctrl` | `Ctrl` |
| Close button | Closes the window; the app stays in the menu bar if the tray is on | Minimises to tray where the tray setting is on, else quits | Same as Windows |

| Sidebar selection | Rounded translucent fill over `NSVisualEffectView` sidebar material |

> **The macOS chrome, and what it took.** The sidebar is
> `NSVisualEffectView` sidebar material with the content running under the
> title bar, as Mail does. Four things had to be true together, and each was
> wrong once:
>
> 1. **An alpha channel in the surface format**, requested through
>    `QSurfaceFormat::setDefaultFormat` before any window exists. Without it a
>    translucent window composites against black however transparent its clear
>    colour is.
> 2. **The effect view must be the window's `contentView`**, with Qt's own
>    view reparented into it. Adding it as a subview of Qt's view puts the
>    material in *front* of everything Qt draws, because a subview is drawn
>    over its parent — `positioned:NSWindowBelow` only orders siblings.
> 3. **The chrome must be applied after `QWindow::show()`.** Replacing the
>    `contentView` before Qt has shown the window leaves Qt unable to order it
>    on screen at all: the process runs with zero windows and no error.
> 4. **Translucent fills must be premultiplied by the QML.** Qt hands
>    CoreAnimation straight alpha, which reads it as `src + dst*(1-a)` and
>    saturates bright fills to white. `Theme.translucent()` premultiplies, and
>    is identity when vibrancy is off.
>
> `NSWindowStyleMaskFullSizeContentView` is set, because with a clear window
> background the title bar has nothing to paint and vanishes, taking the
> traffic lights' backdrop with it. The material fills that band instead, and
> `ChromeMetrics::titleBarInset` keeps the sidebar's contents clear of the
> traffic lights.
>
> Everything above is macOS-only and lives in `AlohaPlatform`.

*As built* (done early, ahead of Batch 12 / G81 — commits 026ec0e, 343a959,
4dbbcde): **the look is chosen once at startup and the chrome follows it.**

- `platform::SystemLook` decides, purely from the OS, `XDG_CURRENT_DESKTOP`
  and the installed styles: `mac`, `fluent` (Windows), `breeze` (Plasma,
  LXQt) or `adwaita` (GNOME and the other GTK desktops), and the Qt Quick
  Controls style that draws it — `FluentWinUI3`, KDE's `org.kde.desktop`
  where installed, else the app's own `AlohaStyle`; `Basic` on macOS.
  `ALOHA_LOOK` / `--look` and `ALOHA_STYLE` override.
  `SystemAppearance` reads the person's accent (QPalette on Windows, macOS
  and Plasma; the XDG Settings portal on GNOME, live), GNOME's interface font
  and its window-button layout.
- `Palette::forLook` gives each look its own neutrals (WinUI 3 over Mica,
  libadwaita 1.6, the Plasma colour scheme) with the person's accent, every
  text role brought to AA against both grounds whatever the accent (a yellow
  accent is darkened, keeping its hue). Boost, favourite and bookmark stay
  Aloha's. `appearance/systemColours` (on by default) switches back to
  Aloha's own palette — kept in `SettingsController`, **not yet offered in
  Settings**. A scheme chosen in the app is pushed to the style hints, so
  Fluent and KDE's style draw dark controls in a dark app.
- **`AlohaStyle`** (`app/style/AlohaStyle`, a static QML plugin): the app's
  own Qt Quick Controls style, falling back to Basic for anything it does not
  draw. Two flavours from `chrome.look`: **adwaita** (libadwaita 1.6/1.7 —
  34 px tinted buttons, suggested-action accent fill for `highlighted`,
  tinted entries with the accent focus ring, 16 px check boxes that fill with
  the accent, the 46 × 26 switch, 12 px popover menus with 6 px items,
  centred-title dialogs with equal-width buttons, the view-switcher tab bar,
  thin overlay scroll bars that widen under the pointer) and **breeze**
  (framed 5 px buttons and fields lit by the highlight on hover and focus,
  highlight-filled menu items, tabs with a highlight foot). Shadows are drawn
  from plain rectangles: no shader, so the software renderer draws them
  too. A destructive button is `highlighted` with `palette.accent` set to
  `Theme.destructive` — the same reads right under Fluent.
- **macOS** wears AlohaStyle too, in a **mac** flavour (the breeze drawing
  at AppKit's sizes: 26 px framed push buttons, accent-filled menu
  highlights): Basic ignores the application palette (its link blue, its
  dark unselected tabs are fixed), and the native macOS style refuses
  customization.
- **Icons** (`platform::iconTable()`, `IconRenderer`, `image://icon`,
  `Icon.qml`): one semantic name per icon ("reply", "boost", "settings",
  70 in all) maps to an SF Symbol, a Segoe Fluent Icons codepoint (checked
  against Microsoft's table) and freedesktop theme names (Adwaita, Breeze).
  The renderer draws a black template; the provider tints it by painting,
  not with a shader, so the software renderer shows it. Where the platform
  has no picture (no theme, an unknown name) `Icon` draws the old text
  glyph, so nothing disappears. Icon-only buttons keep their accessible
  names.
- **Palette sync** (`ui::followTokens`, `StylePalette`): under `AlohaStyle`
  the application palette is built from the design tokens and
  follows them, so a control never disagrees with its window (the dark tabs
  in a light window of Batch 5's finding 22 are gone). Fluent and KDE's
  style keep their own palettes.
- `lookMetrics()` is the one table of per-look sizes: Fluent's 48 px bars and
  4 px corners, Adwaita's 47 px header bars, Breeze's 42 px toolbars. Every
  column's header shares that height.
- Windows (`WindowChrome_win`): the title bar follows the app's scheme
  (`DWMWA_USE_IMMERSIVE_DARK_MODE`, live) and wears Mica on Windows 11 22H2+;
  Segoe UI Variable Text at 10.5 pt where installed.
- GNOME (`WindowChrome_linux`): the window is frameless and its header bars
  are the title bar — `HeaderBarArea` moves and maximises, `WindowFrame`
  gives resize edges and the outline, `WindowControls` draws the buttons on
  the side the button layout says, `PrimaryMenuButton` carries the menu bar's
  table as a main menu; a shader rounds the corners (off under the software
  renderer). Plasma keeps the system frame and the menu bar.
- The sidebar selection is drawn per look (WinUI's fill with an accent pill,
  GTK's tint, Breeze's frame, AppKit's as before); the source switcher is
  WinUI's SelectorBar, libadwaita's toggle group or Breeze's linked buttons;
  "New post" is the platform's primary button outside macOS.

Tested: `tst_AlohaSystemLook` (every desktop's look and style, fallbacks,
button layouts, GNOME fonts, the metrics table) and `tst_AlohaDesign` (the
per-look palettes and contrast). **Unverified:** none of it has run on a real
Windows, Plasma or GNOME session; Mica, the frameless GNOME window, the
rounded-corner shader and the portal reads are compiled and reasoned, not
seen. Not done of G81: themes and density, the accent picker, serif body,
avatar shape, show/hide counts (05 §10 Appearance).

Three chromes is a real cost — three sets of metrics to design, three to keep
from drifting. It is paid because an app that looks like a Mac app on Windows
reads as a port, and this one should not. The cost is bounded by the rule that
**a chrome may not change a layout**: no chrome moves a column, changes a row's
structure, or hides a control. If a difference would require that, it is not a
chrome difference and it does not happen.

## 3. Visual identity

Aloha Social has its own look, and it is the same look on all three platforms.

### Direction

Warm, high-contrast, content-forward. The chrome recedes; media and text do not
compete with it. Where the platform has a material — macOS vibrancy, Windows
Mica — it is used as the platform intends, behind chrome only, never behind
content. No custom blur stacks, no reimplemented title bars.

### Colour

- **Semantic roles only in QML**: `Aloha.background`, `.surface`,
  `.surfaceRaised`, `.separator`, `.label`, `.secondaryLabel`, `.tertiaryLabel`,
  `.accent`, `.accentMuted`, `.destructive`, `.boost`, `.favourite`,
  `.bookmark`, `.mention`, `.hashtag`. **Never a literal colour in a view** —
  asserted in CI by a grep gate, because it is the rule that decays first.
- Every role defined for light, dark, increased-contrast light and
  increased-contrast dark. Defined once in `Aloha.Design` as a JSON token file
  compiled into the binary, not scattered across QML.
- The accent is a warm coral-to-amber; boost is green, favourite is amber,
  bookmark is violet — distinct at the smallest size a badge is drawn and
  distinguishable under the common colour-vision deficiencies, verified by the
  contrast test in [12 §5](12-conventions-quality.md).
- **Themes**: System, Warm Light, Warm Dark, High Contrast Light, High Contrast
  Dark, Dim, Black, plus a custom theme with a user-chosen accent. Themes change
  colour roles only, never layout, never the type scale, never the chrome.
- System theme follows `QGuiApplication::styleHints()->colorScheme()`, which Qt
  wires to the macOS appearance, the Windows apps-theme registry value and the
  XDG `org.freedesktop.appearance color-scheme` portal.
  *As built:* Settings → Appearance → Colour scheme offers Follow the system,
  Light and Dark (the other themes are G81); `SettingsController` resolves it,
  follows `colorSchemeChanged` live, and writes it to the design tokens.

### The accent colour

**The server's, not a preference.** Unchanged from
[Apple 05 §2](../../Apple/docs/05-core-ui.md), including the reasoning and the
arithmetic:

Read from Nextcloud's own `theming` capability — `GET /ocs/v2.php/cloud/capabilities`
at the Nextcloud root, which is public and which the Social API does not
duplicate. An administrator who has themed their Nextcloud has already chosen
the colour their people know that server by; asking again in here gets two
answers to one question.

The colour is taken as an intention rather than used raw. Nextcloud publishes
the primary darkened for a light background and lightened for a dark one; the
app picks the right one per scheme, then checks it against *its* ground — which
is not the one Nextcloud computed against — and walks the lightness until it
reaches 4.5:1. Hue and saturation are held, because those are what make it
their colour. Nextcloud's own default blue needs this: it is 4.0:1 on the app's
light ground. A colour that still cannot be rescued is declined and the app's
accent stays, because an unreadable accent is worse than one that is not quite
theirs.

`onAccent` follows the same rule, measured against the *adjusted* colour, and
prefers the server's `color-text` only where that passes too. Boost green,
favourite amber and bookmark violet never move: they carry meaning.

A plain Mastodon, and a Nextcloud with the Theming app off, leave the app's own
warm accent in place.

### Typography

This is where the desktop most visibly diverges, because there is no Dynamic
Type.

- **Face**: the platform UI font by default — SF on macOS, Segoe UI Variable on
  Windows, the desktop's configured font on Linux — read from
  `QGuiApplication::font()`. **Inter** is bundled and offered as an alternative
  for the person who wants the three platforms to match, and a serif option
  (**Source Serif 4**, OFL) is offered for status body text as a reading
  preference, as on Apple.
- **Scale**: a named scale in `Aloha.Design` — `caption`, `footnote`,
  `subheadline`, `body`, `headline`, `title3`, `title2`, `title1`,
  `largeTitle` — expressed as multipliers of a base size, never as fixed points
  in a view.
- **Base size** is `max(platformDefault, 13pt)` × `textScale`, where `textScale`
  comes from:
  1. the app's own **Text size** setting, a slider from 0.8× to 2.0× in nine
     steps, which is the primary control and the one the UI points at;
  2. multiplied by the OS scale where the OS has one —
     `UISettings.TextScaleFactor` on Windows, `text-scaling-factor` on GNOME,
     nothing on macOS (which scales by display resolution instead, and Qt
     already honours that).

  **This is weaker than Dynamic Type and the specification says so rather than
  pretending otherwise.** Dynamic Type is a system-wide contract that every
  Apple app honours; here the app provides its own control and respects the OS
  where the OS has an opinion. Every layout must still reflow rather than
  truncate at 2.0×, and [12 §3](12-conventions-quality.md) tests it.
- Line spacing is separately adjustable, −1 to +3 steps, applied on top.

### Motion

Every animation is gated on `Aloha.Design.reduceMotion`, which is true when the
OS says so — `NSWorkspace.accessibilityDisplayShouldReduceMotion` on macOS, the
`ANIMATIONS` system parameter on Windows, `gtk-enable-animations` /
`org.gnome.desktop.interface enable-animations` on Linux — or when the app's own
switch is on. Reduce Motion replaces slides and scales with cross-fades and
disables the Shorts auto-advance animation.

## 4. Timeline

The most-used screen. It must be fast and it must never lie about ordering.

### The row

```
┌───────────────────────────────────────────────┐
│ ⟳ Boosted by Alice                            │  ← context line, only when present
│ ┌──┐  Display Name  @handle@host  ·  2h  ···  │
│ │AV│  ┌─────────────────────────────────────┐ │
│ └──┘  │ Content warning: election talk      │ │  ← only when spoiler_text
│       ├─────────────────────────────────────┤ │
│       │ Body text, parsed rich text, with   │ │
│       │ mentions and #hashtags routed       │ │
│       │ in-app and custom emoji inline.     │ │
│       └─────────────────────────────────────┘ │
│       ┌─────────────────────────────────────┐ │
│       │        media / poll / card          │ │
│       └─────────────────────────────────────┘ │
│       ↩ 3     ⟳ 12     ★ 40     🔖     ···    │
└───────────────────────────────────────────────┘
```

Rules, unchanged from [Apple 05 §3](../../Apple/docs/05-core-ui.md):

- **The context line** carries boost attribution, reply attribution, pin markers
  and filter warnings. One line, never two.
  *As built:* boost ("Boosted by …"), else "Pinned", else "Replying to @x",
  "Continued thread" (a self-reply) or "Replying". Filter warnings wait for
  G78. The thread hides the line; the tree already says it.
- **Handles show the host** when it differs from the reading account's host.
- **Content warnings collapse the body and the media**, both; the disclosure
  state is per-status and remembered for the session only.
  *As built:* the state lives on the row and starts open when Settings →
  Reading → "Always expand content warnings" is on.
- **Sensitive media** obeys the account's `reading:expand:media` preference:
  `show_all` renders it, `default` blurs it with the blurhash and one click
  reveals, `hide_all` does not draw it at all.
  *As built:* the server preference is not read yet (G82); the local setting
  "Always show sensitive media" uncovers it in rows, the Photos grid and
  Shorts, and otherwise one click reveals.
- **Every action is addressed by status id**, never by a row of one model:
  like, boost, bookmark, reply, report, translate, poll votes and links work
  the same in Home, the modes, a profile, a saved feed, search results and the
  Post menu, and a change is applied to every list showing that post.
- **Rich content.** *As built:* the display name and body draw custom emoji;
  a bot shows a small badge ("Automated account"); an edited post shows ✎,
  which opens the edit history; every attachment is drawn — one at its aspect,
  two side by side, three or four in a two-by-two grid with "+N" — each with
  an ALT badge or a quieter "No ALT", and a GIF mark. GIFs (gifv films, and pictures whose type is GIF) play in the
  row, silent and looping, while they are on the screen (06 §4); a link card (picture, host, title, description) appears only where the
  post has no media; a quoted post is drawn as a small card (fetched once
  where only its id came) or replaced by the web app's notice for a pending,
  rejected, withdrawn or unavailable quote. The visibility is not drawn yet;
  NC chips (place, Made with AI, archived) wait for G40.
- **Counts** are hidden when zero, and the action row is a single accessibility
  group with per-action actions.
- **Context menu** on right-click — the desktop's long-press — with every
  action: Share, Copy Link, Open in Browser, Translate, Report, Mute
  Conversation, and for own posts Edit, Delete, Delete & Redraft, Pin.
  *As built:* the "⋯" button opens it (no right-click yet), made fresh for
  each opening with only what applies: Open profile; Share… (macOS only),
  Copy link to post, Copy text, Open in browser, Links in this post (open or
  copy each web link); Translate / Show original, Edit history, Mute / Unmute
  conversation; for own posts Pin to / Unpin from profile and Delete… (asks
  "Delete this post?" in the web app's words); then Report post, Mute
  *name*… and Block *name*… on others' posts (each asks first, in
  Apple's words, then their posts leave every list and the cache). Edit and
  Delete & redraft (G45), Add to list (G76), Filter this post (G79), Quote
  (G35), Share as image (G39) and Open in New Window (G09) are not there yet.
- **Polls** *as built:* "N votes · Closed" or "· Ends *date*", and an open
  poll has "Refresh results", which reads it again in place in every list.
- **Hover** reveals the action row's less-used members on a dense row, and
  never moves anything. A control that appears on hover must already occupy its
  space.

Swipe actions have no desktop equivalent and are replaced by **middle-click to
boost** (configurable, off by default) and by the context menu. The Settings
pane's "Swipe actions" section becomes "Quick actions": which two actions are
drawn inline on a row at Comfortable density and above.

### Performance requirements

- A C++ `QAbstractListModel` behind a QML `ListView` with `reuseItems: true`.
  Row delegates are `Item`s with static structure; every conditional part is a
  `Loader` with `active:` bound, never a `Component` recreated per change.
- **No JavaScript in a delegate's hot path.** Formatting — relative times,
  compact counts, the StyledText string — is computed in C++ and exposed as a
  role. A delegate that calls a JS function per binding evaluation is a dropped
  frame at 120 Hz.
- Rich text parsed off the GUI thread and cached by content hash; a row that
  scrolls into view with an uncached parse renders its plain-text projection for
  one frame and upgrades — never blocks.
- Images requested at the exact target size; blurhash placeholder painted
  immediately; **no layout shift** when the real image arrives (aspect from
  `meta.original.aspect`, or the blurhash's own dimensions, or 4:3).
- `cacheBuffer` set to roughly two screens; media prefetch for the next 10 rows,
  cancelled on scroll-direction change.
- Target: the display's refresh rate sustained, no frame over 8 ms.

### Loading and refresh

- Paints from cache instantly. Refresh is implicit on appear (if older than
  60 s) and explicit on `Ctrl/⌘R` or the toolbar button. There is no pull to
  refresh; a mouse wheel overscroll is not a gesture.
- **New content arriving above the current scroll position never moves it.**
  Instead a floating "N new posts" pill appears; clicking it scrolls to top and
  inserts. This is a hard requirement, and with streaming on it is exercised
  constantly rather than once a minute.
- "Load more" gap rows as in [04 §3](04-data-model.md).
- Infinite scroll pages on `next` from the `Link` header, triggered 10 rows from
  the end, one request in flight at a time.
- **Remember position across launches** per timeline, restored only if the
  cached entry is still present.

*As built* (Batch 3, G12/G14/G16):
- My Feed's toolbar carries a small segmented **My Feed · Local · Global**
  (the web app's names; each segment's tooltip is its "About this feed"
  sentence). It replaces the title while there is a choice; a guest sees Local
  and Global; an expired sign-in sees none. The choice is remembered per
  account and each source has its own cache.
- A refresh no longer resets the list. Rows arriving while the top row is in
  view are shown; arriving further down they wait behind **"N new posts"**
  (an accent pill over the list; pressing it lets them in and scrolls to the
  top). Settings → Feeds → "Hold new posts behind a button" off lets them in
  above the reader, who stays where they are.
- A gap draws as **"Load the posts in between"** ("Loading…" while it loads).
- The empty state says "Nothing here yet" with "Follow people and their posts
  show up here." and, on My Feed where Local exists, **"See what's happening
  on this server"**, which switches to Local (Android's).
- Show boosts / Show replies (Settings → Feeds → My Feed) apply to all three
  sources at once. Replies off keeps a thread by its author and replies to the
  reader, as Mastodon's column setting does (Apple hides every reply).
- Older pages beyond the first 200 rows now show: the list grows with what
  arrives instead of reading a fixed 200 from the cache.
- Not built: restoring the position across launches (G10), the 60-second rule
  for refresh on appear, paging from the `Link` header (Home pages from the
  oldest cached id), filling a gap from below.

### Keyboard

The web app's keys, with the web app's guard: they fire only while the list has
keyboard focus, so a letter typed into the search field or the composer is a
letter.

Unlike the Apple app, this applies on **all three platforms**, because all three
have a keyboard and none of them has the iOS focusable-container problem that
confined it to the Mac.

| Key | Action |
|---|---|
| `J` / `K` | Move a focus ring through the posts, scrolling it into view |
| `L` | Favourite the focused post |
| `B` | Boost |
| `R` | Reply |
| `D` | Bookmark |
| `Space` | Quick Look |
| `O` or `Return` | Open |
| `X` | Toggle the content warning |
| `?` | Show the shortcut list |
| `Ctrl/⌘1`–`Ctrl/⌘6` | Switch mode |
| `Ctrl/⌘N` | New post · `Ctrl/⌘⇧N` new window |
| `Ctrl/⌘F` | Search · `Ctrl/⌘R` refresh · `Ctrl/⌘,` settings |
| `Ctrl/⌘Return` | Post, from anywhere in the composer |
| `Esc` | Back, or dismiss |

The list is generated from one table shared by the menu bar, the shortcut
overlay and the Settings → About page, so a shortcut cannot be documented
without existing or exist undocumented.

## 5. Thread view

Unchanged from [Apple 05 §4](../../Apple/docs/05-core-ui.md).

- Fetches `/api/v1/statuses/{id}/context`; ancestors above, the focused status
  enlarged in the middle, descendants below as an indented tree.
- The focused status scrolls to a stable position on open, with ancestors
  already laid out above it — no jump. On a desktop this means the detail
  column's `ListView` positions with `ListView.Contain` after the ancestors
  have been measured, never during.
- Indentation capped at 5 levels with a thread line; deeper replies collapse
  behind "Show N more replies".
- Edit history (`/history`) from the status's menu when `edited_at` is set,
  shown as a diff between versions.
- Favourited-by / boosted-by / quotes / reactions are pushed views.

*As built* (`ThreadModel`, `ThreadPane.qml`): the thread is a `TimelineModel`,
so every entry is the same `StatusRow` every list draws — actions, the post
menu, links, polls, translation, content warnings and sensitive media all
work there by status id. Replies are laid out depth first under what they
answer (the Apple app's `ThreadLayout`): a direct reply sits flush, indentation
stops at five steps, everything below the deepest step folds behind "Show N
more replies", and so does the tail of a top-level branch longer than eight
(its first three show). A fold opens in place. Opening a thread reads the post
again (fresh counts, the posting app) and fetches its link card where the
server left it out. Under the opened post: the full time, "via *app*",
"Edited *date*" (opens the history), "Liked by / Boosted by N people"
(each opens a Likes / Boosts list of people), and a reply field that sends by
the composer's rules — everyone the post names but the reader, the post's
visibility and warning, the character limit, one idempotency key per text —
or hands its words to the composer. The edit history lists versions oldest
first ("As first posted", "Edited"), each later one as a word diff. Quotes and
reactions lists wait for G35 and G34.

## 6. Profile

Unchanged from [Apple 05 §5](../../Apple/docs/05-core-ui.md).

- Header image, avatar, display name with custom emoji, handle, bot badge, join
  date, fields table with verified-link checkmarks, note, counts, relationship
  state.
- Relationship controls: Follow / Unfollow / Cancel request, a **bell** for post
  notifications, a **hide boosts** switch (Nextcloud Social honours `reblogs` on
  `POST /accounts/{id}/follow` and enforces it in the timeline query, not by
  filtering a page), Add to list, Mention, Direct message, Block, Mute (with
  duration and "also mute notifications"), Report, Block domain, Add note.
- Tabs: Posts · Posts & Replies · Media · Videos · Collections · Stories, the
  last two where the server has them.
- Own profile adds Edit profile (`PATCH /accounts/update_credentials`).
  **A Nextcloud with an external identity backend (LDAP, SAML) answers 422 for
  name and avatar**; the UI shows that as "Your server manages your name and
  picture", never as a failure.

*As built* (Batch 5, G58–G61): the tabs are the web app's — Posts (with a
Boosts switch and a featured-hashtag filter, pinned posts first), Photos and
Videos (`only_media` with `media_type`), Tagged on Nextcloud Social, and Saved
on your own profile. The header adds featured hashtags, "Followed by" familiar
followers, a moved-account notice and "Here since" (the web app's words for the
join date). The relationship menu (`ProfileMenu.qml`) carries boosts, the bell,
feature on profile, the private note, remove from followers, block a server,
and Mute with a duration and "also hide notifications"; a block or mute from a
profile asks first, like one from a post. Edit profile (`ProfileEditor`) reads
`verify_credentials`' source, sends only what changed as multipart, re-encodes
pictures from pixels (no EXIF or GPS) and can remove the picture and banner;
when the server owns the name and picture the rest still saves. **Not built:**
Posts & Replies and Stories tabs; Add to list and Mention from the
menu wait for G76 and G46.

## 7. Notifications

Unchanged from [Apple 05 §6](../../Apple/docs/05-core-ui.md): v2 grouped where
`capabilities.groupedNotifications`, v1 otherwise; groups as one row with a
stacked avatar row; mentions, polls, edits and moderation decisions never group;
filter chips across the top backed by `types`/`exclude_types`; unread count from
`/api/v2/notifications/unread_count`; the read marker via `POST /api/v1/markers`
and **markers never move backwards**; the policy screen with its five decisions
and the footnote that on Nextcloud Social **`drop` behaves as `filter`**; the
requests inbox with per-sender Accept/Dismiss and bulk actions.

*As built* (Batch 3, G68/G15): the list pages older with `max_id` ten rows
before the end ("Loading older activities"), below the oldest row's id (v1) or
its `page_min_id` (v2); a poll adds what is new without dropping older pages.
"Mark all as read" and "Refresh" sit beside the filter chips (Mark all as read
only on All). Rows newer than the read marker are tinted and bold, with "You're
caught up" under the last; see [08 §7](08-notifications-sync.md). The filter
chips' labels are still untranslated literals.

*As built* (Batch 4, G67/G64): `NotificationRow` is the one row, used here
and in the tray popover. The avatar opens the person; the row opens the post,
or the person where there is none (a follow, a request, a sign-up); a v2 group
of more than one says "Show all 4 others" and opens "Everyone in this
activity" (`/api/v2/notifications/:group_key/accounts`, in the Liked by
dialog); a mention's row has a menu (right-click, or "⋯" on hover) with Mute
conversation / Unmute conversation. Rows sit under the web app's day sections,
Today · This week · Earlier (the web app's "New" heading is not drawn: the
tint and "You're caught up" already mark it). Nextcloud Social's own kinds
(short reactions and replies, photo tags, the year in review, the Bluesky
kinds) have the web app's summaries, and a mention of a direct post reads
"bob sent you a private message". A poll inserts, moves and changes rows
rather than resetting the list, and the list stays where the reader is unless
they were at the top. **Follow requests** wait above the rows on All and
Follows, as on the web: "2 people ask to follow you", each with Accept and
Reject; an answer takes the person off at once and puts them back, with
"Failed to accept the follow request", if the server refuses. The list is read
at sign-in, when Activities opens, and when a new request arrives in a poll.
Activities counts as read only while its window is focused.

What the desktop adds: the notifications list is also the **tray popover's**
content ([09 §4](09-platforms-integrations.md)), rendered from the same model,
so there is one notification surface and not two that can disagree.

## 8. Search and Explore

Unchanged from [Apple 05 §7](../../Apple/docs/05-core-ui.md), with the search
field living permanently at the top of the sidebar rather than in a pushed
screen.

- **Search** — `/api/v2/search` with `type` narrowing, `resolve=true` when the
  query looks like a URL or a handle. Three sections: Accounts, Hashtags, Posts.
  Recent searches stored locally and clearable.
  `/api/v1/accounts/search` for the composer's `@` autocomplete, since no other
  route substitutes for it.
- **Explore** — trending hashtags with the period selector the server supports
  (`1h`, `12h`, `1d`, `3d`, `10d`), trending posts, trending links, suggested
  accounts (dismissible), the directory.
  Nextcloud Social's `Tag.history` carries a single bucket and `accounts` is
  always `0` — **do not draw a sparkline from one point** or claim a participant
  count. Show uses only.
- **Other servers' directories** (`/api/v1/directories`) as an extra section
  where the capability is present.
- **The directory** — this instance's own, opted-in accounts only, ordered by
  most recently active or joined, with a footer that says nobody appears without
  opting in.
- **The follow constellation** — the `/api/v1/follow_graph` walk drawn rather
  than listed: you in the middle, everybody the walk found on rings around you,
  each star sized by how many of your follows follow them. Deterministic
  golden-angle placement rather than a physics simulation, because the same
  graph has to draw the same way twice, or dragging it becomes a way of losing
  somebody you had just spotted. Capped at 24 stars. A per-device switch, off by
  default.

  Drawn with a QML `Canvas`-free implementation: a repeater of `Item`s over a
  `ShapeRenderer` for the rings. It must remain interactive at 24 stars with
  hover, which rules out re-rendering a canvas per frame.

### Messages

Unchanged: a new message opens on **mutual follows**
(`/api/v1.1/direct/compose/mutuals`) rather than an empty search field, because
most messages go to somebody already followed and making a person search for
them first is a step that answers its own question. Search is underneath, and
the section does not appear on a server without the route.

A conversation can be deleted and the whole list marked read. Deleting takes the
conversation off the list and leaves the messages alone on both sides — a later
message brings it back — which the row says, because "delete" reads stronger
than what it does.

## 9. The menu bar

Native on macOS, in-window elsewhere, identical in content. Every item carries
its shortcut from the one shortcut table, and every item is enabled or disabled
from the same state the corresponding control uses.

**As built** (`ActionTable`, `MenuBar`, `Main.qml`'s `runAction`): an item
whose feature does not exist yet is hidden and has no shortcut, rather than
shown and dead. None is left.

| Menu | Items today |
|---|---|
| **File** | New Post · New Window · Open Link… · Drafts… · Scheduled Posts… · Close Window · Quit |
| **Edit** | Undo · Redo · Cut · Copy · Paste · Select All (sent to the focused text field) · Find… · Settings… |
| **View** | My Feed · Photos · Videos · Shorts · News · Audio (`Ctrl/⌘1`–`6`; each enabled while its feed is in the sidebar) · Activities (`Ctrl/⌘0`) · Refresh (the list on screen) · Toggle Sidebar · Show Columns · Show Trends · Focus · Catch Up · Back (`Ctrl/⌘[`) |
| **Post** | Reply · Boost · Like · Bookmark · Open · Translate · Copy Link · Copy Text · Open in Browser · Edit Post · Delete & Redraft… · Delete Post… (own posts; asks first) · Report Post… — on the post `J`/`K` are on, else on the one open in the thread pane |
| **Account** | My Profile · Follow Requests (opens Activities, where they wait) · Add Account… · Sign Out… (asks first) |
| **Window** | Minimise · Mini Timeline · Zoom |
| **Help** | Keyboard Shortcuts · Go to… (`Ctrl/⌘K`) · About This Server · Report an Issue · About Aloha Social |

The detail column shows the most recently opened of a thread, a profile and a
saved feed, with the others underneath; Back and `Esc` close the one on top.
A post opened from a profile therefore appears over it, and closing it returns
to the profile.

Off macOS the parentless `QMenuBar` is never shown, so the window draws the
same menus from `MenuBar::entries()`: the menu bar, or GNOME's main menu, and
only the one that shows is filled. With Plasma's global menu Qt hands the
window's bar to the panel. One owner per key: the keys the menu
carries are not also QML `Shortcut`s.

The full design:

| Menu | Items |
|---|---|
| **File** | New Post · New Window · Open Link… · Open Draft… · Attach from Nextcloud… · Close Window · Quit |
| **Edit** | Undo · Redo · Cut · Copy · Paste · Paste and Match Style · Select All · Find… |
| **View** | Home / Photos / Video / Shorts / News / Audio · Notifications · Explore · Density (Compact/Comfortable/Spacious) · Text Size · Theme · Toggle Sidebar · Enter Full Screen |
| **Post** | Reply · Boost · Favourite · Bookmark · Translate · Copy Link · Open in Browser · Report · Mute Conversation · Edit · Delete |
| **Account** | Switch to… · My Profile · Activities · Follow Requests · Add Account… · Sign Out |
| **Window** | Minimise · Zoom · Bring All to Front (macOS) · the open-window list |
| **Help** | Aloha Social Help · Keyboard Shortcuts · About This Server · Release Notes · Report an Issue |

On macOS the application menu additionally carries About, Settings (`⌘,`),
Services, Hide and Quit, which `QMenuBar` places automatically from the standard
menu roles. Those roles must be set explicitly — Qt's heuristic placement by
title is locale-dependent and wrong in translation.

## 10. Settings

Grouped and searchable, in its own window on macOS (`⌘,`, as macOS expects) and
as a modal pane within the main window on Windows and Linux (`Ctrl,`).

The sections are [Apple 05 §9](../../Apple/docs/05-core-ui.md)'s, with the
platform-specific deltas marked:

- **Accounts** — list, add, reorder, sign out, per-account settings.
- **Appearance** — theme, accent, **text size**, line spacing, serif body, font
  (platform / Inter), avatar shape, density, show/hide counts.
- **Modes** — which modes appear and in what order.
- **Timeline** — default timeline on launch, restore position, show boosts, show
  replies, quick actions, middle-click action, "N new posts" pill.

  *As built* (Batch 3): one **Feeds** tab, per account — the feeds (My Feed,
  Photos, Videos, Shorts, and News where offered; no reordering), with Apple's
  footer "Each feed is its own screen. Only what this server can source is
  offered.", then **My Feed**: Show boosts, Show replies, and Android's "Hold
  new posts behind a button". Default timeline on launch, restore position and
  the rest are not built.
- **Media** — autoplay video (on by default, every network), loop shorts, start
  muted, sensitive-media policy, image cache ceiling, **hardware decoding**
  (auto / on / off, because a bad driver is a real thing on Linux and Windows).
- **Composer** — default visibility, default language, default sensitive, always
  show the content-warning field, confirm before posting, thread numbering.
- **Notifications** — per-type toggles, **desktop notification style**, quiet
  hours, the server-side policy screen, the requests inbox, the sync mode
  (Live / Frequent / Normal / Battery Saver / Manual, [08 §3](08-notifications-sync.md)).
  *As built* (Batch 4, G65): a **Notifications** tab — "Show desktop
  notifications" (per account), "Tell me about" with eight kinds (Mentions and
  replies, Follows and follow requests, Likes, Boosts, Polls, New posts, Edits,
  Notices from your server; per account), Quiet hours from/to in whole hours
  (the person's, not the account's; off, 22:00–07:00 when turned on), and
  "Pause notifications for an hour" / "Resume now". Desktop notification
  style, the policy screen, the requests inbox, the digest and the sync mode
  are not built; the poll interval stays on the Sync tab.
- **Translation** — the server-translation toggles. [10](10-ai-features.md).
- **Filters** — v2 filter management. **v2 only**: a filter of three words is
  three ids in v1 and one in v2, and an editor that mixed the two would delete
  the wrong row. Keywords edited in place with `keywords_attributes[n][…]`,
  removals sent with `_destroy`. Saving refreshes the local store so a new
  filter takes effect over cached content immediately.
- **Sound** — a tick on a like, a breath of air on a post, a two-note chime for
  a direct message. Device-local, never sent to the server, off until turned on.
  (The Apple section is "Sound & touch"; there is no haptics here.)
- **Desktop** *(new)* — start at login, close to tray, tray icon style
  (colour / monochrome), global compose hotkey, default window on launch,
  hardware media keys, single-instance behaviour. [09](09-platforms-integrations.md).

  *As built* (Batch 4, G66/G116): "Show in menu bar" (macOS) or "Show in the
  system tray", "Keep running in the tray when the window is closed" (not on
  macOS, where the tab says instead that closing the last window keeps the app
  running), and "Open at login" with Apple's words, the Login Items approval
  and the reason where it cannot be offered. The rest is not built.
- **Nextcloud** *(new placement)* — Login Flow v2 connection, Files browsing,
  disconnect. [03 §8](03-auth-and-accounts.md).
- **Moderation** — the moderator's screens, where the account is an
  administrator. [11 §6](11-safety-privacy-distribution.md).
- **Privacy & Safety** — blocked accounts, muted accounts, blocked domains,
  the Nextcloud Desktop account lookup switch, data & storage, clear cache.
- **Your year** — the annual report over `/api/v1/annual_reports`: an archetype
  in a sentence, a month-by-month chart of posts and arrivals, the hashtags, and
  the three posts that travelled furthest. Nextcloud Social serves this and its
  own web client has no page for it. `generate` is still called before reading.
- **Updates** *(new)* — a switch and, when there is one, the newer version, on
  the About page. Absent from a Flatpak and from distributions' packages, which
  something else updates. [11 §7](11-safety-privacy-distribution.md).
- **About** — version, licences, source link, the keyboard shortcuts, the
  server's privacy policy and terms (`/instance/privacy_policy`,
  `/instance/terms_of_service`, both of which 404 where the administrator has
  published none — the row is then hidden, not shown broken), and **About this
  server**: the weekly activity series, the instances it has heard of, and the
  servers it refuses where the administrator publishes that list. Each of the
  three can legitimately answer with nothing, so each hides itself rather than
  showing a broken row.

## 11. Empty, error and offline states

Unchanged from [Apple 05 §10](../../Apple/docs/05-core-ui.md). Every list has
three non-default states and each is designed, not a spinner:

- **Empty** — an illustration-free, one-line explanation and, where possible, a
  primary action ("Follow some people", "Find your first server").
- **Error** — what failed, in plain language, with Retry. Never a status code
  alone. A 422's message is shown verbatim after a lead-in.
- **Offline** — cached content plus a persistent inline strip, not a blocking
  overlay. Actions taken offline queue and say so.

*As built* (Batch 3, G14): when a My Feed refresh gets no reply at all, a quiet
strip under the toolbar says **"Offline — showing what's cached"** until the
next refresh or gap load succeeds; a refusal (a 4xx/5xx) is said in the status
line instead. The expired sign-in banner (Batch 1) takes precedence. Announcements
(G17) sit above My Feed (source My Feed only) as a card — "Announcement(s)",
each with "Got it" (dismissed on the server), "Show read" / "Hide read", and
reactions with Apple's five to add; a server without the route shows none.

One desktop addition: **disconnected** is distinct from offline. When the
machine has a network but the streaming socket has dropped and polling has taken
over, the sidebar shows a small, quiet indicator and the Notifications header
says "Live updates unavailable — checking every N minutes". A person who can see
the difference will not report the second as the first.

## 12. The break reminder

When someone has used the app for a long stretch without a break, a calm
screen suggests one. They can dismiss it and keep scrolling. The behaviour,
the timing and the words are a contract shared with the server's web client,
the Apple app and Android, and are identical on all of them. The length of
the stretch is **each person's own choice**, per account, made in Settings —
not an administrator's ([02 §8](02-server-api.md) for where it is stored).

### What counts

`aloha::ui::BreakReminderClock`, owned by `SessionController` and exposed to
QML as `session.breakReminder`.

- Time counts only while **the application is active**
  (`Qt::ApplicationActive`), **the main window is visible and not
  minimised** — macOS keeps an app active with its only window in the Dock —
  and **a signed-in account is showing**. Reading a server anonymously never
  counts; neither does the sign-in flow.
- **A break resets it**: away (inactive, hidden or minimised) for **10 minutes
  or more in one go** and the count starts from zero. A machine that sleeps
  with the app in front is treated the same way: its timer fires late, and a
  gap of ten minutes between two ticks is a break, not ten minutes of
  scrolling.
- **It survives a relaunch.** The accumulated seconds and the moment the app
  was last in front are kept in `QSettings`
  (`wellbeing/breakReminder/accumulatedSeconds`, `…/lastForegroundAt`),
  written on every change and checkpointed once a minute while counting, so
  quitting and reopening within ten minutes carries on.
- **The limit** is the active account's chosen length
  (`BreakReminderPreference`, below): 0 is off, never chosen is 30. A new
  limit applies at once and keeps what has been counted — a lower limit
  already passed brings the reminder up immediately, a longer one lifts it,
  Off takes it down. Switching account switches to that account's length.
- **At the limit** the reminder shows and the count stops. **"Keep scrolling"
  — or Escape — dismisses it and starts a fresh count**, so the next one comes
  after another full limit. Away for ten minutes while it shows also clears
  it: that was the break it asked for.
- The clock does not poll. One single-shot timer is armed for the limit or the
  next one-minute checkpoint, whichever is sooner, and only while counting —
  [12 §8](12-conventions-quality.md)'s idle budget.

### The setting

`aloha::ui::BreakReminderPreference`, owned by `SessionController` and exposed
as `session.breakReminderPreference`; drawn by `BreakReminderSetting.qml` in
**Settings → Reading**, after "Ask before boosting", where the other reading
choices are.

- Label **Break reminder**; a drop-down of **Off, 15 minutes, 30 minutes,
  45 minutes, 1 hour, 1.5 hours, 2 hours** (0, 15, 30, 45, 60, 90, 120). A
  value set elsewhere that is none of these — on the web, or by another
  client — appears as its own **"N minutes"** entry in its sorted place,
  rather than being snapped to the nearest; choosing a preset removes it.
- Help line: **Suggest a break after this long without one. You can always
  dismiss it and keep scrolling.**
- **Where it lives** ([02 §8](02-server-api.md)): on an Aloha Social server,
  on the server, so every device agrees — read on every account change
  (launch included) and whenever the Settings window opens; written with
  `PATCH /api/v1/social/break_reminder`. Anywhere else — and with nobody
  signed in — in `QSettings` under `accounts/{id}/breakReminder/minutes`,
  per account. The last known server value is kept there too, so the clock
  has the right limit at launch before any request returns.
- **Optimistic.** A choice shows, and reaches the clock, at once. If the
  server refuses it, it goes back to the last value known to stick and a
  short line under the help text says so — in the secondary label colour,
  not a warning colour. The next change clears it. Replies for an account
  that has since been switched away from are dropped, and of several quick
  changes only the newest decides what shows.

### The screen

`BreakReminder.qml`, over the whole main window's content (above the media
viewer), with a near-opaque `Theme.background` backdrop that swallows clicks
and the scroll wheel. A raised card in the centre:

- a soft leaf in `Theme.accentMuted` / `Theme.accent` — decorative, ignored by
  screen readers;
- **Time for a break?** — the title, `Accessible.Heading`;
- **You have been scrolling for {minutes} minutes. Maybe stretch, look away
  from the screen for a moment, or come back later.** — `{minutes}` is the
  limit, through `qsTr("…%n minutes…", "", n)`. The English catalog
  (`app/i18n/alohasocial_en.ts`) carries the singular, so 1 reads "1 minute";
- **Keep scrolling** — the only action, the style's ordinary highlighted
  button, focused when the screen appears; Return, Enter and Space press it,
  and Tab stays inside.

The root is `Accessible.Dialog` named by the title and described by the body,
so a screen reader gets title then body. Colours are theme roles only; there
is no warning sign, no destructive colour, no sound and no desktop
notification. It fades in and out, and under Reduce Motion it simply appears.
Text sizes come from the type scale, so it reflows at 2.0×.

**Never in the way of work.** While the composer window, the report sheet or a
sign-in is open, `held` is set and a due reminder waits; it appears when they
close and is never lost. It is never shown with nobody signed in. Because the
composer is its own window, the reminder could not touch a draft even if it
did appear — but the contract asks for waiting, and waiting is what it does.
Main.qml's own Escape shortcut is disabled while the reminder shows: two
enabled shortcuts on one key are ambiguous and Qt fires neither.

## As built — Batches 7–13

Where this document's plan and the app now differ, the app is described
here; GAPS.md numbers name each part.

- **Get started.** An account that follows two people or fewer is offered a
  few skippable pages once (`GettingStartedController`, `GettingStarted.qml`):
  trending hashtags, the server's suggestions and starter packs, and moving
  the people one follows elsewhere. A server with nothing for a page has no
  such page. "Find people to follow" on an empty My Feed opens it again.
- **Search and Discover (G73, G74).** Search has All / People / Hashtags /
  Posts, recent searches on this computer, and "Look up on other servers"
  (resolve only when asked). Discover is a sidebar destination: People
  (suggestions, directory), Hashtags, Posts, Links. Under Focus (G91) its
  trends are hidden.
- **Keys (G02, G03, G109, G41).** J/K or the arrows, O/Return, L, B, R, D in
  every list (`ListKeys.js`); Space shows the selected post whole (Quick
  Look, `PeekPopup`); Ctrl+K "Go to…" over modes, menu items and accounts.
- **Direct messages (G70)** open as a chat (`ChatController`).
  Pictures and videos go with a message as they do with a post: the paperclip,
  pasting or dropping fills the same tray, one for each conversation, and a
  picture alone is a message. Media in a message is shown in its bubble and
  opens in the viewer; sensitive media stays covered until clicked.
- **Appearance (G81).** Colour scheme, and a theme over it: Standard, Warm,
  High contrast (all text 7:1), Dim and Black (dark only) —
  `Palette::withVariant`, tested per look. Density (row padding), serif body
  text, "Show the numbers" (off until switched on: post, profile and story counts; synced with `/api/v1/social/counts` on
  Nextcloud), reading column width (G113), Play sounds (G42).
- **Settings.** Storage (G84: post cache and an on-disk image cache with
  Clear cache), About (G85: version, licences with their texts, source,
  Report an Issue), Search settings (G86, over the labels the pages show).
  Help → About This Server shows rules, activity, policies, peers and
  refused servers; anything a server does not publish is left out.
- **Open where I left off (G10):** the mode, the open post and the top of My
  Feed, per account, restored after launch.
- **Windows and columns (G09, G113).** Open in New Window (a thread with a
  model of its own); File → New Window (a feed window); Window → Mini
  Timeline (always on top); View → Show Columns (Activities beside My Feed
  from 1280 px) and Show Trends (Discover at the side from 1500 px).
- **Reading (G39, G100, G44).** Read as article (the thread's author's posts
  in one column, minutes to read, serif); Share as Image (a card, copied or
  saved at 2×); Translate thread / Show originals; event cards with Add to
  calendar (an RFC 5545 .ics), Add to Nextcloud Calendar, Take part.
- **Celebrations (G42).** A small burst when the reader's own press turns
  on a like or a boost; none under Reduce motion.
- **Drag and drop (G110).** A post's address drags out from its time, media
  from its tile; anything dropped on the window starts a post with it.
- **Focus (G91).** Account menu, tray and View: no numbers, no boosts, no
  trends, notifications held until it is off.
  It lies over "Show the numbers" and "Show boosts" and changes neither:
  the first is kept on the server and followed by the person's other apps.
- **Nextcloud Social's own pages.** Each is a `ServerPageWindow` made by
  `ServerPagesHost`, opened by name (`session.pages.open("statistics")`) from a
  menu, Settings or Ctrl+K. It closes when another account is shown.
- **For you (2026-12-22).** Each post says why it is there. "For you settings"
  (sliders beside the feeds, Ctrl+K) pauses the learning, shows and removes
  what was learned, and starts over; a post's menu has "Show fewer like this"
  with an undo. `ForYou` tells the server what was opened and what was scrolled
  past, in batches, and nothing before the person has seen the notice. How long
  a short was watched is not sent.
- **About a post, on Nextcloud Social only (2026-12-22).** `Status::social`
  keeps the keys only this server has, and the store with it: the place (opens
  what else was posted there), who is named in a picture, a reply its author's
  thread put away, who may reply and quote. All of them change from the post's
  menu.
- **Discover and profiles (2026-12-22).** Starter packs, and the popular photos
  and videos as a grid; on a profile its collections, and on your own the
  featured hashtags with "Edit…". The server has no route to make a pack.
- **Watch page (2026-12-22).** Title, facts, chapters and the maker's support
  line from the post's `video`; chapters written into a description work on any
  server (`VideoDetails`).
- **Moving (2026-12-22).** `MovingWindow`: a copy, imports with their progress,
  moving here by the old handle, aliases, moving away, people from an Instagram
  archive. `DeleteAccountWindow` deletes the Social account. `AccountMoving`
  asks for both and says the server's refusals by their code. Moving the
  Bluesky identity along is not offered.
- **Catch up (G27).** View → Catch Up: My Feed since the visit began, by
  person and kind, newest or most talked about.
- **Pinned feeds (G26).** Lists, hashtag groups (any / all / none, local),
  Bookmarks and Favourites pinned after My Feed / Local / Global, shown in
  the main column. Not done: another server's public timeline.
- **Collections (G77)**, **the Bluesky bridge (G89)**, **moderation (G94,
  with its own sign-in for admin scopes, see 03)** and **acting as another
  account (G11: like, boost, bookmark)** are windows or menu items of their
  own. A merged timeline over several accounts stays out (00 §7).
- **The Nextcloud Assistant (G97–G99)**, off until switched on in Settings →
  Nextcloud: Rewrite in the composer, Describe in the attachment tray,
  Summarize in the thread header (see 10 §5).

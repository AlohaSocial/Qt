# 06 — Media modes

The product's differentiating idea, unchanged. Six modes, each a distinct
top-level destination with its own navigation model, layout and interaction.

## 1. Why modes rather than filters

Unchanged from [Apple 06 §1](../../Apple/docs/06-media-modes.md). A photo post, a
40-minute talk, a 12-second vertical clip and a linked article want four
different screens. A single list that renders all four is what every Mastodon
client already does, and it is why people install Pixelfed's and PeerTube's apps
alongside it.

Each mode owns its own timeline key and cache (`mode:photos:home`,
`mode:video:public`, …), its own source selection, its own layout and player
behaviour, and its own Explore surface where the server has one.

What they share: the account list, the status model, the composer, the media
viewer, the action set, and the moderation tools. A post boosted in Shorts is
boosted in Home.

## 2. Sourcing

Unchanged from [Apple 06 §2](../../Apple/docs/06-media-modes.md).

| Mode | Nextcloud Social | Any other server |
|---|---|---|
| Home | `/timelines/{home,public}` | same |
| Photos | `+ only_media=true` | filter to statuses whose attachments are all images, over-fetch ×3 |
| Video | `+ only_video=true` | filter to statuses carrying a `video` attachment, over-fetch ×5 |
| Shorts | `+ only_media=true&only_short=true` when advertised | as Video, then classification, over-fetch ×8 |
| News | `+ only_news=true` | **mode hidden** — there is no client-side equivalent worth faking |
| Audio | filter to `audio` attachments | same |

Client-side filtering rules, unchanged and load-bearing:

- Over-fetching is capped at 5 upstream pages per user-visible page, and the
  loop stops early if a page returns fewer than `limit` rows.
- A filtered-out status is still cached as a `status` row (Home may need it) but
  gets no `timeline_entry` in the mode's timeline.
- **The `Link` cursor from the last upstream page fetched** is what the mode
  pages from, so no rows are skipped.
- The mode's empty state says, once, that this server does not support media
  filtering and results may be sparse.

*As built* (Batch 3, G12): each mode has its own source — My Feed (home),
Local (`/timelines/public?local=true`) or Global (`/timelines/public`) —
chosen in the mode's toolbar, remembered per account and per mode as Android
does, and cached under its own key. Shorts has no toolbar and keeps the
default until G21. A guest gets Local and Global; a source the server switched
off in Mastodon 4.4's `timelines_access.live_feeds` is not offered. "For you"
is a source too where the server has it.

A mode shows its cached posts first, reads the head cold and pages on by the
`Link` cursor to the end ([04 §3](04-data-model.md)). Where the app picks the
posts out itself, one search ends after 5 upstream pages or 20 matches; when it
found none the empty state says so and offers "Look further back". Offline and
failed are said as such, with "Try again". Grids and rows load the server's
preview picture, the viewer the full one.

## 3. Video mode

For PeerTube-style long-form video.

### Layout

- **Content column**: an adaptive grid of 16:9 cards, minimum 320 px — thumbnail
  with duration badge and watched-progress bar, title (the first line of the
  status body or the `spoiler_text`), channel/author row, view context, action
  row.
- **Detail column**: the player, description, and comment thread.
- A narrow window collapses the grid to a single column of large cards and
  pushes the player over the content.

### Sections

1. **Continue watching** — `GET /api/v1/videos/continue`, shown only when the
   capability is present and the list is non-empty. Excludes anything under 10 s
   watched and anything past 95 % (the server drops those itself).
2. The selected timeline.

### The player

`MpvPlayer`, a `QQuickRhiItem` over one `mpv_handle` and one
`mpv_render_context` ([01 §3](01-architecture.md)). libmpv replaces `AVPlayer`
and `AVPlayerViewController`, and the substitution is why libmpv is in the
dependency list: everything below is stated in terms of HLS behaviour that Qt
Multimedia does not offer uniformly.

**Source selection, in order — unchanged from Apple, and the ordering is the
contract:**

1. `attachment.hls_url` — the local transcoding ladder's master playlist, where
   the administrator enabled `video_ladder` and the job has run. Adaptive
   bitrate, so it is always preferred.
2. For a federated PeerTube video, `GET /media/playlist/{nid}` — the rewritten
   HLS playlist that proxies every segment back through the Nextcloud.
   **Never point the player at the origin host**: Nextcloud's CSP forbids it,
   and it would announce every viewer to a server they did not choose.
3. `attachment.url` — the plain file. `GET /media/{uuid}` honours `Range` and
   always sends `Accept-Ranges: bytes`, so seeking works.

**Fallback is mandatory.** A 404 on the master playlist means no ladder exists,
and the correct response is to play `url`. A ladder that fails mid-stream falls
back to `url` at the current position.

*As built.* The player opens only what the account's server gives as an
attachment's `url`, never its `remote_url`. On Nextcloud Social those are the
server's own proxy routes. Another server may name another host there (its media
storage, or for a PeerTube video the origin), and the app follows it as every
other client does: hosts are not compared. What libmpv is held to is the kind
of address: `http` and `https`, for the file itself and for everything a
playlist names, so none of them reaches a file on this computer, and
certificates are checked.

mpv configuration, set once per handle and not user-tunable:

```
hwdec=auto-safe          # per-OS: videotoolbox / d3d11va / vaapi-copy
vo=libmpv
profile=low-latency      # Shorts only
demuxer-max-bytes=…      # from the preload budget below
cache=yes
keep-open=yes            # the last frame stays; the end is `eof-reached`
keep-open-pause=no       # the end is not a pause: finished(), and Play starts again
pause=yes                # nothing plays before play()
ytdl=no                  # no youtube-dl, ever; this is not a general player
load-scripts=no          # no user scripts from the host system
osc=no  osd-level=0      # the UI is QML
input-default-bindings=no
```

`ytdl=no`, `load-scripts=no` and `input-default-bindings=no` are security
settings, not preferences: an embedded mpv that reads the host's `mpv.conf` and
scripts directory would let a local file change what this app does with a remote
URL.

Player features: playback rate 0.5×–2×, subtitle and audio track selection where
the media has them, a chapter list where the description carries timestamps,
frame-accurate seeking, and volume independent of the system.

**Picture-in-Picture** has no cross-platform API and, with libmpv rather than
`AVPlayer`, not even a macOS one. It is replaced by **Detach player**: the
player moves to its own frameless, always-on-top window with a minimal transport,
resizable with a locked aspect, position and size remembered. Available from the
player toolbar, the `Post` menu and `Ctrl/⌘⇧P`. It is not PiP and the label does
not claim it is.

**AirPlay and external playback** are absent. macOS system-wide AirPlay from the
audio device still works for sound.

### Watch positions

Unchanged from [Apple 06 §3](../../Apple/docs/06-media-modes.md).

- Report `POST /api/v1/statuses/{nid}/watched` with `position` and `duration`
  **every 10 seconds of playback and on pause, window hide, and dismissal** —
  coalesced, never more than once per 5 s.
- Never report for a video under 10 s of watched time.
- Mirror locally in `watch_position` so the progress bar is right offline.
- A video watched past 95 % is forgotten by the server; the client mirrors that
  and clears its local row.
- "Remove from Continue Watching" calls `DELETE /api/v1/statuses/{nid}/watched`.
- **This is per-reader, never federated, never shown to anyone else.** The UI
  must not imply otherwise.

### Comments

The status's `/context` descendants, as a threaded comment list below the
player. Posting a comment is an ordinary reply through `POST /api/v1/statuses`.

### Dislikes are read-only

Unchanged. A federated PeerTube video carries `dislikes_count` and `disliked`,
and the row shows the count. It is **not** a button: the server publishes the
field and serves no route to write one (`DislikeService` is wired to no
controller), so a button there 404s on every video that has one.

## 4. Shorts mode

For Loops-style short vertical video. Aloha Social can supply an authoritative
shorts feed: the client probes `/api/v2/config` for the advertised Shorts
feature and limits, including on restored accounts. Where supported, Home,
Local, Global and the server-ranked For You source use the dedicated
`only_short=true` narrowing with `only_media=true`. These results do not
undergo the local classifier, and use a separate timeline cache from legacy
heuristic results. Other servers retain the local fallback. Stories are
handled in the separate Stories view, not mixed into this kept-clips feed.

### Classification

On servers without the dedicated filter, classification is a pure function in `AlohaModels` with the same fixture
corpus the Apple app tests against. A status is a **short** when it carries
exactly one attachment of kind `video` (or `gifv`) and:

```
duration ≤ 180 s            // from meta.original.duration
AND aspect ratio ≤ 1.0      // from meta.original.{width,height}
```

Promoted despite failing the aspect test when: the status or its tags contain
`#loops`, `#short`, `#shorts`, `#reel`; or `meta.original.duration ≤ 60 s`
regardless of aspect.

Where `meta` is missing — which happens, since Nextcloud Social fills `meta`
only for what it probed — classification is **deferred**: the status is
provisionally excluded, and reclassified once the player reports dimensions and
duration. Here that is mpv's `width`, `height` and `duration` properties on
`file-loaded`. The reclassification is persisted to `status.content_kind` so it
costs nothing twice.

### Experience

- A full-height vertical pager in the content column, one short per page, edge
  to edge within the column, with the action rail and caption overlaid. In a
  maximised window it may take the whole window (`Ctrl/⌘⇧F`), hiding the
  sidebar and detail.
- Autoplay on appear, loop, **start muted with a persistent mute toggle whose
  state is remembered** across sessions and modes.
- Preload: the next **3** items and the previous 1. At most 3 live players in
  the `PlayerPool`; everything else is a poster image.
- **Interaction**, and this is where the desktop diverges most, because a mouse
  is not a thumb. Every gesture has a pointer equivalent and a key:

  | Apple gesture | Here |
  |---|---|
  | Vertical swipe | Wheel / trackpad scroll, `J`/`K`, `↑`/`↓`, Page Up/Down |
  | Double-tap to favorite | Double-click, or `L` |
  | Long-press to pause and scrub | Click to pause; the scrubber appears on hover over the lower third |
  | Edge swipe to the profile | Click the avatar, or `P` |
  | Tap to unmute | `M`, or the rail's speaker |

  The heart burst on favorite is kept, and respects Reduce Motion.
- Action rail on the trailing edge: avatar (click → profile, with a follow
  badge), favorite, boost, comment count → thread panel, share, more.
- Caption overlay at the bottom: author handle, body truncated to two lines and
  expandable, hashtags clickable.
- Sensitive shorts are **not** autoplayed under `default` or `hide_all` policy;
  they show the blurhash and a click to play.
- Reduce Motion replaces the paging animation with a cross-fade and disables
  auto-advance at the end of a loop.
- Playback pauses when the window is hidden, minimised or occluded
  (`QWindow::visibility` and the `Expose` event, not focus — a background window
  the person can still see should keep playing), and when the pager is scrolled
  past 3 items in under a second.

### Autoplay policy

**Unchanged, and it is a product decision rather than a technical one**
([Apple 06 §4](../../Apple/docs/06-media-modes.md)).

Autoplay is always on, everywhere, on every network. Shorts, video cards in
Video mode, and video and GIFV attachments in Home and Photos all play on
appear. There is no network condition under which the app declines to play a
video.

What follows from it:

- **No "metered connection only" setting.** A single Settings toggle, *Autoplay
  video*, defaults on and exists for the person who wants silence rather than
  for the network.
- **Adapt the bitrate, not the decision.** Where a video has an HLS ladder,
  mpv's ABR chooses the rung; on a connection Qt reports as metered
  (`QNetworkInformation::isMetered`) the ladder is capped via
  `hls-bitrate=min` rather than refused, so the same video plays at a smaller
  rung instead of not at all.
- **Preload stays bounded** so "always on" does not mean "always downloading":
  3 items ahead and 1 behind in Shorts, only the visible card elsewhere,
  cancelled on scroll-direction change. On a metered connection preload drops to
  1 ahead; the visible video still autoplays.
- **On battery**, preload drops to 1 ahead and hover-preview in the Video grid
  is disabled. Playback is not affected.
- **Sensitive media is still not autoplayed** under the `default` or `hide_all`
  reading policy — that is a consent decision, not a network one, and it stands.
- **Audio never starts unmuted.** Autoplay means picture; sound is the person's
  choice, and the mute state persists across sessions and modes.

The Settings line under the toggle states the cost: "Videos play automatically,
including on metered connections."

**As built:** the toggle is Settings → Reading → "Play videos automatically"
(default on). It decides whether the short on screen and a video opened in the
media viewer start by themselves; a click, `Space` or `P` plays and pauses
either way, and the paused state is drawn. A GIF (`InlineLoop.qml`) plays in its
row, silent and over and over, while its middle is on the screen and the list
is not moving; it stays a still with this setting off, with Reduce motion, or
covered as sensitive. In-row videos in Home and Photos do not play inline yet,
and there is no preload or metered/battery adaptation.
"Start videos muted" holds for every video player (watch page, viewer, Shorts,
24-hour shorts); a video taken into its own window keeps the sound it had. A window
closed to the tray, or closed on macOS while the app runs on, pauses its video;
the mini-player's sound goes on.
A sensitive short stays covered until clicked (which also plays it), unless
"Always show sensitive media" is on.

## 5. Photos mode

For Pixelfed-style image posts. Unchanged from
[Apple 06 §5](../../Apple/docs/06-media-modes.md).

- **Grid** (default): an adaptive square grid, blurhash placeholders,
  multi-attachment posts carrying a stack badge. Column count follows the window
  width, minimum cell 180 px. A slider in the toolbar sets cell size, remembered.
- **Feed**: a single-column large-image feed with full captions and the action
  row — the layout people expect from a photo app.
- The toggle lives in the mode's toolbar and is remembered.
- Clicking a cell opens the media viewer (§8) with the caption, alt text, author,
  action row, and a "View post" affordance that opens the thread in the detail
  column.
- **Collections** where `capabilities.collections`: an Albums section in the mode
  and on profiles, backed by `/api/v1/collections`. Create, rename, delete, add
  and remove posts. Drag-and-drop between albums, which a desktop can do and a
  phone cannot.
- **Explore** where the Pixelfed routes are present: trending posts, trending
  hashtags, network trending, popular accounts
  (`/api/v1.1/discover/…`). These are backed by the same `TrendService` and
  `SuggestionService` as the Mastodon trend routes, so nothing can be popular on
  one and absent from the other — do not merge or dedupe them; the Pixelfed
  shape is picked here because it is image-first.

## 6. 24-hour shorts

The code and the server's routes call them stories; a person reads "short".
Where `capabilities.stories`. Unchanged from
[Apple 06 §6](../../Apple/docs/06-media-modes.md).

- A horizontal carousel at the top of **Photos mode** and on profiles: own
  shorts first, then followed accounts', in the order
  `/api/v1/stories/carousel` returns, which is the order to play them in. Unseen
  ones ring-highlighted from the `seen` flag.
- Clicking opens a full-screen short player: click-forward, click-back (left
  third), hold-to-pause, `Esc` or swipe-down to dismiss, segment progress bars
  across the top, `←`/`→` to move.
- `POST /api/v1/stories/{id}/seen` fires as each becomes visible; it is
  idempotent, so a repeat is a no-op rather than a second view.
- Own shorts show `view_count`, which the server fills only on
  `/stories/carousel` and `/stories/self` — how many people watched is told to
  the poster and to nobody else. Who they were and what they said back are
  Pixelfed's `v1.2` routes: `/stories/viewers`, `/stories/reactions`,
  `/stories/react`, `/stories/comment`. **Pixelfed names the short in a `sid`
  parameter rather than in the path** — `PixelfedController` serves no
  `/api/v1/stories/{id}/…` shape at all, so a path-style call 404s however
  reasonable it looks.
- **As built:** under somebody else's short are the Apple app's eight emoji and
  a "Reply…" field (`StoryAnswerBar.qml`, `StoryAnswers`); under one's own,
  "Seen by" and "Reactions" open the list. The number of viewers follows "Show
  the numbers". The short waits while somebody writes, reads a list or is asked
  about ending it. The server takes five answers from one account to a short,
  a reaction of 20 characters and a reply of 500, and only from followers;
  the app says which of these it was.
- Posting: one image or video from the composer's Short affordance —
  `media_id` required, `caption` ≤ 500 characters, `duration` clamped to 3–30
  seconds, max 40 live at once.
- Expiry: never longer than 24 h from insert, enforced client-side as well as by
  the server, because the promise of the feature is that the thing goes away.
  Ending one early is `DELETE /api/v1/stories/{id}`, falling back to
  `POST /api/v1.1/stories/self-expire/{id}` on a 404 — a 404 on the first must
  not read to the poster as "could not be deleted".
- **Expect the carousel to be sparse.** Pixelfed only fans shorts out to
  instances it has identified as Pixelfed, so shorts from Pixelfed accounts do
  not arrive at a Nextcloud Social instance at all. The empty state says "No
  shorts right now", never anything that reads as an error.

## 7. News and Audio modes

Both off by default, enabled in Settings.

*As built* (Batch 3, G23/G83): News is a sidebar row and View → News (Ctrl+5)
once switched on in Settings → Feeds, which offers it only where
`onlyNewsFilter` was detected. It reads `only_news=true` from the chosen
source and draws the ordinary rows, as Android does — the large link-card
layout below is not built. Audio is listed nowhere (sidebar, View menu,
Settings → Feeds) until playback exists (G22).

**News** — only where `capabilities.onlyNewsFilter`. A reading-oriented list:
large link cards from `Status.card` (title, description, provider, image), the
poster's comment above, and a reader-friendly row height. Clicking the card
opens the link in the **system default browser** — there is no
`SFSafariViewController` here, and an embedded browser would mean shipping
Chromium. The setting is "Open links in" (default browser / copy link), and the
Apple app's Reader-mode preference has no counterpart. Clicking anything else
opens the thread.

**Audio** — statuses whose attachments are `audio`. A list with inline players,
a persistent mini-player docked at the bottom of the sidebar, background
playback, and **system media integration**: `MPNowPlayingInfoCenter` on macOS,
`SystemMediaTransportControls` on Windows, MPRIS 2 on Linux — so hardware media
keys, the macOS Now Playing widget, the Windows media flyout and every Linux
desktop's media applet control it. Title from the status body's first line,
artist from the author, artwork from the attachment preview or the author's
avatar. A playback queue is built from the visible list.
*As built:* the mini-player has a small button with the speed (0.75×–2×,
remembered, told to the system) and a sleep timer (15–60 minutes, or the end of
the track; the sound fades over the last ten seconds, then pauses).
[09 §6](09-platforms-integrations.md).

## 8. The shared media viewer

One component, used from every mode and from the thread view. Unchanged in
capability from [Apple 06 §8](../../Apple/docs/06-media-modes.md), retargeted to
a pointer.

- Full-screen within the window, or its own window (`Ctrl/⌘⇧Return`), over a
  dimmed backdrop.
- **Zoom** to 5× on scroll-wheel or `+`/`-`, pan by drag when zoomed,
  double-click to toggle fit/fill.
- **Drag to dismiss** with interactive scaling and backdrop fade; a matched
  transition from the source cell, implemented as a shared overlay item
  animating between `mapToItem` rectangles.
- **Move between a status's attachments** with `←`/`→`, the wheel's horizontal
  axis, or the edge affordances, with an index indicator.
- **Alt text**: an "ALT" badge on any attachment carrying a `description`;
  clicking shows it. Where a description is missing the badge is absent —
  never a fake one.
- Actions: Save As… (a real file dialog, and the desktop's advantage over the
  phone's Photos permission dance), Copy Image, Copy Link, Share, Open in
  Browser, and for video the transport and Detach player.
- Video inside the viewer uses the same source ladder as §3.
- Keyboard: arrows to move, space to play/pause, `+`/`-` to zoom, `0` to fit,
  `Esc` to dismiss.
- The viewer is one QML component taking a list of attachments and a start
  index, and knows nothing about which mode opened it.

## 9. Cross-mode rules

Unchanged, and they are what keep six modes from becoming six apps:

1. **One status, one truth.** An action taken in any mode updates the shared
   `status` row and every mode showing it, in the same frame — which here means
   the store's change signal, applied as a `dataChanged` in every live model.
2. **Modes never disagree about visibility.** Filters, blocks, mutes and the
   sensitive-media policy apply identically everywhere.
3. **A mode with no server support is hidden, not broken.** News on a
   non-Nextcloud server simply does not appear in the sidebar.
4. **No mode invents content.** Nothing is re-ranked, re-ordered or injected.
   Ordering is the server's, filtering is the reader's.

## As built — Batch 10

Shorts play their video (a `videoUrl` role) with a full action rail; audio
plays in a docked mini player with the system's media controls
(`NowPlayingService`: Now Playing on macOS, MPRIS on Linux); videos open a
watch page with Continue watching, and every video has one transport
(`VideoControls`: speed, subtitles, sound tracks, Pop out, Full screen).
Photos reveal sensitive pictures on click and favorite on double click; emoji
reactions and quotes where the server has them; a rail and player for
24-hour shorts over Photos (`StoriesController`), with posting one.

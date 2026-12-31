# 07 — Composer

## 1. Shape

One composer, always a **separate window**. `Ctrl/⌘N` from anywhere,
`Ctrl/⌘Return` to post, `Esc` to dismiss with the save/discard prompt. Several
composer windows may be open at once, each with its own draft and its own
account.

A separate window rather than a sheet because a desktop composer is something
people leave open while reading, drag files onto, and switch away from — all of
which a modal sheet makes worse. Replies opened from a timeline row open in a
composer window too, positioned near the pointer and carrying the reply context.

```
┌─────────────────────────────────────────────┐
│  [avatar ▾ account]                         │
├─────────────────────────────────────────────┤
│ ⚠ Content warning                          │  ← shown when enabled
├─────────────────────────────────────────────┤
│ Replying to @bob — "original text…"        │  ← reply context, collapsible
├─────────────────────────────────────────────┤
│ What's happening?                           │
│                                             │
├─────────────────────────────────────────────┤
│ [thumb][thumb][+]           ALT ALT         │  ← media strip
├─────────────────────────────────────────────┤
│ ▣ Poll                                      │  ← when added
├─────────────────────────────────────────────┤
│ 📷 🎞 📊 ⚠ 🌐 😀 📎          1 ▾    4 812  │  ← toolbar, thread index, counter
│                            Cancel    Post   │
└─────────────────────────────────────────────┘
```

Toolbar, left to right: add media · record video · poll · content warning ·
visibility · emoji · attach from Nextcloud. Right: thread position, character
counter, then the action buttons. The Apple app's ✨ Intelligence button is
absent — see [10](10-ai-features.md).

## 2. Text entry

- A QML `TextArea` over a C++ `QSyntaxHighlighter`-equivalent that colours
  mentions, hashtags and URLs by applying character formats to the document's
  changed block only. **Never re-scan the whole document on a keystroke**: at
  the 5000-character limit Nextcloud Social allows, that is a visible stall.
- **Autocomplete** triggered by `@`, `#` and `:`, in a popup positioned at the
  caret via `TextArea.positionToRectangle`:
  - `@` → `GET /api/v1/accounts/search?q=…&resolve=false&limit=8`. **This route
    specifically** — no client substitutes `/api/v2/search` for it, and
    Nextcloud Social serves it precisely because a composer needs it.
  - `#` → `GET /api/v2/search?type=hashtags` plus local recent tags.
  - `:` → the instance's `/api/v1/custom_emojis`, cached 24 h, grouped by
    `category` where present. Only emojis marked `visible_in_picker` are listed
    — but a hidden shortcode typed by hand still renders, so never reject one.
  - Debounced 250 ms, cancelled on further typing, results cached per query for
    the session. `↑`/`↓` move, `Tab` or `Return` accept, `Esc` dismisses without
    closing the composer.
- **Character counter** reads `configuration.statuses.max_characters` (5000 on
  Nextcloud Social, 500 on stock Mastodon) and `characters_reserved_per_url`,
  and counts a URL as that fixed cost. Spoiler text counts against the same
  budget, as Mastodon does. Over-length disables Post and the counter turns
  destructive.
- Language defaults from `preferences["posting:default:language"]`, falls back
  to `QLocale::system()`, overridable per post.
- **Paste** handles text, image data, file URLs and HTML (taken as its plain
  text). `Ctrl/⌘⇧V` pastes as plain text.
- **Drag and drop** of files onto the window adds attachments; onto the text
  area, a dropped URL inserts as text.

### The three games

Unchanged, and deliberately a faithful port of Nextcloud Social's
`src/utils/composerCommands.js` — a post written here and a post written in the
web app must say the same thing.

`/dice`, `/flip` and `/pick` are each **replaced by their result before the post
is sent**, so what travels is plain text ("🎲 4", "🪙 heads", "🎯 pizza") and a
Mastodon reader sees exactly what a reader here sees. Nothing is rolled on the
server and nothing can be re-rolled afterwards: the result is part of what was
posted.

A command is only a command at the start of a line or after a space, so a link
containing `/dice` is left alone. `/dice` takes an optional number of sides,
clamped to 2…1000. `/pick` runs to the end of its line and takes commas, or
" or " when there are none, up to 20 options, and is not a game with fewer than
two. A hint under the box says which games a post has to play; it never shows a
number, because the roll happens once, at the moment of posting.

Randomness comes from `QRandomGenerator::system()`.

### A short post as a card

Unchanged, and the mechanism ports better here than it had any right to.

Up to 120 characters, with nothing attached and no poll, can go out drawn big on
colour — six backgrounds, the first in the writer's own hue. Nextcloud Social's
`ShortComposerDialog.vue` and `textCard.js`.

Drawn to a 1080×1080 picture and uploaded as an ordinary attachment rather than
invented as a new kind of post, so it federates as what it looks like. The words
travel three ways: as the post, as the picture's description, and in the picture
— so nothing is lost on a server that only sees text, and a screen reader gets
the post rather than "image".

**The same QML item is both the preview and what is rendered**, grabbed with
`QQuickItem::grabToImage()` at a 1080×1080 target, so the two cannot drift —
the same property the Apple app gets from rendering a SwiftUI view. The grab is
asynchronous and its result is checked: **a card that cannot be drawn stops the
post**, as the web's does. Quietly becoming a plain post the writer did not
choose is worse than saying so.

## 3. Visibility and content warnings

Unchanged from [Apple 07 §3](../../Apple/docs/07-composer.md).

- Visibility: Public · Unlisted · Followers only · Direct. Default from
  `preferences["posting:default:visibility"]`. A reply **cannot be less
  restrictive than the post it replies to**; the picker clamps and says why.
- Direct replies lock to Direct and show the participant list.
- Content warning: a toggle that reveals the `spoiler_text` field; a setting
  makes it always visible. `sensitive` is set automatically when a CW is present
  and can be set independently for media.
- Interaction policy (`PUT /api/v1/statuses/{nid}/interaction_policy`) where the
  capability is present: who may reply, boost, quote. Three pickers behind a
  disclosure, not on the main surface.

## 4. Media

- Up to `configuration.statuses.max_media_attachments`, enforced before the
  picker opens.
- Sources: the native file dialog (`QFileDialog`, which on all three platforms
  is the system's), drag-and-drop, paste, screen capture where the platform
  allows it, camera and microphone capture (§4.3), and **Nextcloud Files** (§6).
- **Pre-flight against the server's real limits** before upload: MIME type in
  `configuration.media_attachments.supported_mime_types`, size under
  `image_size_limit` (10 MB default) for images and `video_size_limit`
  (2048 MB default) for video. Two different ceilings, because the server reads
  an image whole into memory and copies a video a chunk at a time. Exceeding
  either produces an in-app explanation and an offer to downscale or trim —
  never a server 422 the person has to interpret.
- **HEIC/HEIF and camera raw are transcoded to JPEG** before upload unless the
  server's supported types include them.
- Upload via `POST /api/v2/media` (falling back to `/api/v1/media` on 404), one
  at a time with a concurrency cap of 2. Progress is shown per file in the
  composer, in the taskbar/dock badge, and in the tray tooltip — the desktop's
  substitute for a Live Activity ([09 §4](09-platforms-integrations.md)).
- An upload in flight when the app quits is **resumed, not restarted**: the
  draft records the attachment's local path and upload state, and the queue
  picks it up on next launch. There is no background `URLSession` here; a
  process that has exited cannot upload, and pretending otherwise would lose
  the file.
- Uploaded media is not public until a post attaches it and that post is public
  or unlisted — the server decides this, and the composer must not imply the
  file is already shared.
- The server's MIME sniffing runs **after** the declared-type check, so a file
  that lies about its type is refused at upload with a 422. Surface it as "That
  file isn't the type it claims to be."

### Adjustments

The eight Nextcloud Social offers, with the same names and the same numbers as
its `imageFilters.js`: Original, Mono, Noir, Warm, Cool, Vivid, Faded, Sepia.
Deliberately mild — a filter that cannot be undone after upload should not be
the kind that ruins a photograph.

The preview is a QML `ShaderEffect` over the thumbnail already on screen, so
flicking through the row costs nothing; only Save redraws the pixels, through a
`QImage` pass on a worker thread applying the same arithmetic as the shader. The
shader and the CPU path are generated from **one table of coefficients**, and a
test asserts they agree to within one level per channel — two implementations of
the same filter that can disagree is the defect this arrangement exists to
prevent.

JPEG in, JPEG out at quality 92; PNG stays PNG so a screenshot does not gain a
black background where its alpha was; GIF and animated WebP are left alone,
since they would come back as their first frame. **Never throws**: a filter is a
decoration, and losing somebody's upload because the image pass would not
cooperate is not a trade worth making.

The picture as it was chosen is kept **on disk**, not in memory — ten at this
server's ceiling is a hundred megabytes — so a second filter is applied to the
original rather than stacked on the first. Baking one in is a second upload,
because no route replaces the bytes behind a media id; the description is
carried across and the old attachment is dropped for the server's own media
sweep to collect.

### Alt text

Unchanged from [Apple 07 §4](../../Apple/docs/07-composer.md), minus the
generator.

- Every attachment shows an **ALT** badge: filled when a description exists,
  outlined when it does not.
- A setting, **on by default**, warns before posting when any attachment lacks a
  description. It warns; it never blocks.
- Editing alt text after upload uses `PUT /api/v1/media/{id}`.
- Alt text travels as the ActivityPub `name`, both directions — so what is
  written here is what a remote reader gets.
- **There is no alt-text generator here.** [Apple 10 §4](../../Apple/docs/10-ai-features.md)
  calls it the highest-value Intelligence feature and it is the one this port
  most regrets losing. See [10 §4](10-ai-features.md) for what would be needed
  to bring it back.

### Video and short video, and capture

- **Capture** from the composer uses `QMediaCaptureSession` from Qt Multimedia —
  the one place Qt Multimedia is used, because capture is a different problem
  from playback and Qt's capture path is adequate on all three platforms.
  Standard capture for landscape/long video, and a **vertical capture** mode for
  shorts (portrait-framed, 15/30/60 s presets, hold-to-record, camera switch).
  Camera and microphone permission prompts are the platform's; a refusal is
  reported in one line and the rest of the composer keeps working.
- **Trim** before upload with an mpv-backed scrubber and a handle pair, exported
  by remux where the trim falls on keyframes and by re-encode where it does not,
  through mpv's own encoding path at a bitrate chosen from the size ceiling. A
  video that cannot be brought under the ceiling is refused with the ceiling
  stated.
- Optional downscale presets (Original / 1080p / 720p) shown with their
  resulting file size before upload.
- A short posted from vertical capture gets `#shorts` appended only if the
  person opts in, once, with a remembered choice — never silently.

## 5. Polls, threads, drafts, scheduling

Unchanged from [Apple 07 §5](../../Apple/docs/07-composer.md).

- **Polls**: 2 to `configuration.polls.max_options` options,
  `max_characters_per_option` enforced, multiple-choice toggle, hide-totals
  toggle, expiry picker bounded by `min_expiration`/`max_expiration`. A poll and
  media are mutually exclusive, as Mastodon requires.
- **Threads**: a segmented composer, each segment with its own text area, media,
  CW and poll. Posting chains them: the first `POST /api/v1/statuses` returns an
  id; each subsequent post sends `in_reply_to_id` of the previous. **A failure
  mid-thread stops, keeps what posted, and offers Retry from the failed
  segment — it must never post a duplicate.** Optional auto-numbering ("1/5")
  appended at post time, off by default.
- **Drafts**: rows in `draft`, autosaved every 2 s of inactivity, on window
  blur, and on close. A dismissed non-empty composer offers Save Draft /
  Discard / Keep Editing. The drafts list is reachable from the composer, the
  File menu and Settings. Drafts carry their media as **local file paths plus
  any already-uploaded `media_id`s** — reopening a draft does not re-upload what
  is already on the server unless the id has expired.
- **Scheduled posts**: where `POST /api/v1/statuses` accepts `scheduled_at`
  (Nextcloud Social runs a cron for these). A date picker with a minimum of
  +5 minutes, managed from a list backed by
  `GET/PUT/DELETE /api/v1/scheduled_statuses` — note this route sends **no
  `Link` header**, so it is fetched whole and not paged.
- **Idempotency**: every `POST /api/v1/statuses` carries an `Idempotency-Key`
  header holding a UUID generated when the composer opened and regenerated only
  when content changes. This is what makes retry-on-timeout safe, and it is not
  optional. Whether Nextcloud Social honours it is
  [14 §3](14-open-questions.md) question 1, inherited unresolved.

## 6. Attach from Nextcloud Files

Where `capabilities.mediaFromNextcloudFiles`. Unchanged in mechanism from
[Apple 07 §6](../../Apple/docs/07-composer.md).

`POST /api/v1/media/from-file` with `path` relative to the person's own user
folder and `description`. The bytes are copied server-side, so a picture already
on the Nextcloud never travels to the machine and back — on a 200 MB video this
is the difference between possible and not.

- Where the person has connected their Nextcloud
  ([03 §8](03-auth-and-accounts.md)), the picker is a real WebDAV browser over
  `/remote.php/dav/files/{loginName}/`: `PROPFIND` with `Depth: 1` parsed by
  `QXmlStreamReader`, folders, thumbnails from `/index.php/core/preview`, and
  only the file types this server's `supported_mime_types` accepts — offering a
  `.docx` the upload will refuse is a wasted click.
- Without that connection it degrades to a path field with recent paths, which
  still works because the server resolves the path itself.
- A traversal, a folder, or a missing file is a 422 — surfaced as "That file
  isn't in your Nextcloud files".
- The same MIME filter and size ceiling apply as to an upload.

**A desktop addition worth having:** where the Nextcloud Desktop client is
installed and syncing, a file dragged from its synced folder is recognised by
path and offered as a server-side attach rather than an upload, with one line
saying so. The path is derived from the desktop client's configured local
folder, read the same way as [03 §9](03-auth-and-accounts.md) reads its account
list, and the person can decline and upload the bytes instead.

## 7. Offline and failure

Unchanged from [Apple 07 §7](../../Apple/docs/07-composer.md).

- Posting offline queues the status in `draft` with `queued_for_send = 1` and a
  visible "Will post when you're back online" state.
- The queue drains on connectivity return — on the `QNetworkInformation`
  reachability signal, not a timer — in order, one at a time, with the stored
  idempotency key.
- A queued post can be edited or cancelled before it sends.
- A 422 surfaces the server's message and reopens the composer with everything
  intact.
- A 401 pauses the queue for that account and prompts re-authentication rather
  than discarding anything.

## 8. Editing

Unchanged from [Apple 07 §8](../../Apple/docs/07-composer.md).

- `PUT /api/v1/statuses/{id}` with the same fields, plus `media_attributes` for
  alt-text-only changes.
- Edit mode fetches `/api/v1/statuses/{id}/source` for the original plain text
  and spoiler — **never the rendered HTML**.
- Editing shows a note that followers will see the post was edited, and the edit
  appears in `/history`.
- **Delete & Redraft** is a distinct action: it fetches `/source`, opens a fresh
  composer prefilled, and deletes the original only after the new one posts
  successfully.

## As built — Batch 6 (G45–G49, G51, G52, G54, G57, G82)

- **Editing and redrafting (G45).** `beginEdit` reads the post and
  `/statuses/:id/source`; posting PUTs it with `media_ids` and
  `media_attributes` (the media are re-attached, not uploaded again; their
  descriptions travel with the edit). Who sees it cannot change. A poll:
  Nextcloud Social keeps it as it is, so it is shown but not sent; Mastodon
  deletes a poll an edit does not name and restarts its clock, so it is sent
  with the time it has left (a closed one is reopened for the server's
  minimum of five minutes, which the editor says). Delete & redraft asks
  first, reads the post and its source, and only then deletes with
  `delete_media=false` as the web app does; the draft (text, media, poll,
  quote, reply, language) is stored before the composer opens with it.
- **Attachments.** An attachment that failed blocks posting until it is tried
  again or removed. Descriptions are sent when typing pauses and always before
  the post. A 202 upload is polled with a backoff up to 30 s for as long as it
  takes. Pictures made here (pasted, filtered, cards) live in
  `outgoing-media` in the app's data folder, readable by the person only, and
  go when no draft needs them.
- **Suggestions (G46).** The word at the caret (`@…`, `#…`, `:…`) is looked up
  220 ms after typing stops: `/api/v1/accounts/search`, `/api/v2/search?type=hashtags`,
  the server's custom emoji. Arrows, Return/Tab and Escape drive the list.
  An emoji picker offers the server's emoji, then thirty common ones.
- **Drafts and the outbox (G47).** `DraftRepository` (the `draft` table;
  schema 2 adds `extra_json`). Autosave 2 s after the last change; closing
  with something written offers Save draft / Discard / Keep writing; an edit
  is never a draft. A post that cannot reach the server (a transport error)
  is queued with its idempotency key and sent when the session is online
  again or the account is signed in; a refused one becomes an ordinary
  draft. The composer and the outbox send through one class, `PostJob`, from
  the stored draft: it carries every choice (quote, policies, place, team, AI
  mark), and after each part of a thread it is saved as what is left. A post
  the server holds for review (`held_for_review`) is not sent again. File → Drafts…, and the own profile's **Drafts** tab (G57).
- **Several accounts.** Every account that posts has a client and an uploader
  of its own (`PostingAccounts`), signed in as nobody else. What is being
  written, uploaded or waiting stays with the account it was started for when
  another one is shown; an empty composer follows the shown account. The
  outboxes of all accounts drain side by side.
- **Posting as.** With a second account signed in, or a team on the author's
  Nextcloud (`/api/v1.1/teams`), the line at the top is a menu. Moving to
  another account looks up the answered and the quoted post there
  (`/api/v2/search?resolve=true`), sends the pictures again as that account,
  names people with their server, and leaves out the place and the team. An
  edit, a half-sent thread and media without a local file (a GIF, a file from
  Nextcloud) stay where they are, and the menu says why. A team goes out as
  `post_as`, and can't be combined with a scheduled time.
- **Conversations.** What is written stays in the box until the server has
  taken it, per conversation; a failure says why. A Talk link goes only into
  the conversation the call was started from.
- **Scheduled posts (G48).** A month grid and hour/minute picker beside the
  presets; File → Scheduled Posts… lists them with Change time, Post now
  (the scheduled one is cancelled first; should posting then fail, it is in
  the drafts) and Cancel. The last two, and deleting a draft, ask first.
- **Threads (G49).** "Add to thread" adds parts; they post as a chain, each
  answering the one before with its own idempotency key, numbered `n/m`
  unless switched off. A failure part-way keeps what was not posted,
  answering the last part that was. A thread cannot be scheduled.
- **Small controls (G51, G52).** Content-warning presets (Spoiler, Food,
  Politics, Mental health, Eye contact, Work); "Mark media as sensitive";
  "Post it as a card…" renders the text on one of five grounds at 1080 px and
  attaches it with the text as its description; every ISO 639-1 language by
  name. Pasting an image or image files attaches them.
- **Preview and confirmation (G54), defaults (G82).** A preview of the post;
  "Some media has no description" → Add a description / Post anyway when
  Settings asks for it; "Ask before posting". Settings → Posting: who sees
  new posts, their language, sensitive by default, the two warnings, start
  videos muted — per account, the server's `/api/v1/preferences` until
  chosen here.
- **Not built:** the text-card's own fonts and layouts beyond one; language
  detection; Android's "Unlisted replies to public posts" and "re:" before a
  reply's warning;
  the three-way sensitive-media choice (Reading keeps its switch).

## As built — drafts in the browser and on several devices (G104, 2026-12-22)

`DraftSync` keeps the drafts in step with `Aloha Social/Drafts/<ID>.json` in
the account's Files, in the Apple app's format (`DraftFile`; its `docs/14` §7),
which the web app and the Android app write as well, so all of them
share the folder. It is a three-way merge against a ledger of
what was last agreed (`accounts/<id>/draftSync`): a sent or deleted draft
leaves a tombstone for 60 days, only an unchanged draft is replaced or deleted,
and two different edits both survive, the older as a copy that says so. Fields
only another app knows travel on unchanged. Files are written with `If-Match`.
The draft open in the composer is left alone. Whether a draft waits to be sent
is the device's own business and is not in the file; neither are attachments
that were not uploaded yet, only their number.

## As built — Batches 10–13

- **Quotes and who may quote (G35)**, **24-hour shorts (G55)** and **Nextcloud's
  fields (G56: reply policy, made with AI — the hashtag `#AIgenerated`, which
  is what the server reads — place, GIFs, Attach from your
  Nextcloud)** — Batches 10 and 11.
- **A 24-hour short of one's own** (`StoryComposer.qml`): a picture moved and zoomed
  into 9:16 with emoji and text stickers, a few words on one of six grounds,
  or a video as it is. Pictures and words are drawn at 1080×1920 and uploaded
  as a JPEG from the private folder (`StoriesController::postPicture`); the
  words of a text short are its description. The dialog stays until the short
  is up. A picture Qt can't decode is uploaded unchanged. No camera, and no
  trimming: the server keeps a video's first 30 seconds.
- **Pictures (G50).** "Edit picture" in the attachment tray: the eight
  adjustments (Original, Mono, Noir, Warm, Cool, Vivid, Faded, Sepia —
  `applyPhotoFilter`, applied to the original with its EXIF orientation and
  uploaded in its place) and a focal point sent as `focus` with the media
  update. Video trim is not done.
- **Rewrite (G97)** and **Describe (G98)** through the person's Nextcloud
  Assistant, when connected and switched on; a description is filled in as
  a draft "please check".
- **Starting a post from outside (G08, G110, G115):** `--compose`,
  `alohasocial://compose?text=&url=`, media files opened with the app, a drop
  on the main window, the global shortcut and macOS Services.

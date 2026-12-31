# 08 — Notifications and sync

## 1. The constraint, inverted

The Apple app's document 08 opens with a constraint: Nextcloud Social serves no
streaming API and no Web Push, so **polling is the baseline and the app is
designed around polling being normal**. On a phone that is the whole story,
because a phone's process does not stay alive.

Here it is inverted. A desktop app runs for hours with a socket it can hold
open, and on any server that offers streaming — real Mastodon today, Nextcloud
Social when it grows one ([Apple 14 §4](../../Apple/docs/14-open-questions.md)
item 3) — **live updates are the normal case and polling is the fallback**.

Both paths are built, both are tested, and the app must be correct and pleasant
on either. What it must never do is *look* the same on both: a person on a
polling server should be able to tell, and [05 §11](05-core-ui.md) specifies the
indicator that tells them.

## 2. Two tiers

```
                 ┌──────────────────────────────────────┐
  primary        │ Streaming  (urls.streaming_api set   │  → WebSocket, held open
                 │             AND /health answers 200) │    while the app runs
                 ├──────────────────────────────────────┤
  fallback       │ Polling    (always, underneath)      │  → adaptive interval
                 └──────────────────────────────────────┘
```

Tier selection is per account, from `ServerCapabilities.streamingUrl`, which is
**probed rather than trusted** ([02 §3](02-server-api.md)) — a server that
advertises a streaming URL its own reverse proxy will not upgrade is common
enough in self-hosting that believing the advertisement would strand people on a
dead socket.

**The tiers compose; they do not replace each other.** With a socket open,
polling continues at a long safety-net interval, because a WebSocket can be
silently dead — an idle TCP connection through a NAT that has forgotten it looks
exactly like a quiet timeline. This is the Apple app's rule for its streaming
upgrade path, kept, and it is the reason the app does not go mute when a laptop
wakes from sleep on a different network.

The Apple app's two push tiers — Web Push to APNs, and the Nextcloud push proxy
— are **absent**. Both terminate at APNs or FCM, neither has a desktop
counterpart, and a desktop app does not need one because it is running. The
`webPushVapidKey` capability is still read and stored, so a future headless or
mobile target has it, and nothing subscribes.

## 3. Sync modes

One setting, five values, replacing the Apple app's four:

| Mode | Streaming server | Polling-only server |
|---|---|---|
| **Live** (default where streaming exists) | Socket open; poll every 5 min as the safety net | Not offered |
| **Frequent** | Socket open; poll every 5 min | Poll per the table below, halved |
| **Normal** (default otherwise) | Socket open; poll every 10 min | Poll per the table below |
| **Battery Saver** | Socket open only while the window is focused; poll every 30 min | Poll per the table below, doubled |
| **Manual** | No socket, no poll. Refresh on demand only. | Same |

### Polling intervals

The Apple table, adapted — a desktop has no screen-off state and no Low Power
Mode, but it does have window focus and a battery.

| State | Active account | Other accounts |
|---|---|---|
| Window focused, interacting | 30 s | 180 s |
| Window focused, idle > 2 min | 60 s | 300 s |
| Window unfocused or minimised | 120 s | 600 s |
| On battery | ×2 all intervals | ×2 |
| System reports low power / power-saver | ×2 further | ×2 further |
| Machine asleep | nothing; resume on wake, immediately | same |

**Wake from sleep is an event, not an interval.** On resume the app: revalidates
every socket (a `ping` with a 5-second deadline, then reconnect), issues one
immediate unread-count poll per account, and refreshes the visible timeline. A
laptop opened after four hours should be current before the person has focused
the window.

### What is polled

Per tick, in priority order, with a budget of 3 requests per account:

1. `GET /api/v2/notifications/unread_count` (or v1) — cheapest, drives the
   badge.
2. `GET /api/v1/timelines/home?min_id={newestCachedID}&limit=40` — only when the
   Home mode is visible or was in the last 5 minutes.
3. `GET /api/v2/notifications?min_id={newestCachedID}&limit=40` — only when step
   1 reported a change.

The currently-visible timeline is polled instead of Home when it differs. No
other timeline is polled; they refresh on appear.

*As built:* every tick reads My Feed's head cold (`limit=40`, whatever source
is chosen — see [04 §3](04-data-model.md)), the first page of notifications
(merged over what is loaded, so older pages stay; nothing redraws when nothing
changed) and the unread count. There is no request budget and no "only when
visible" rule yet. When nothing on the first page of notifications is known, up
to four more are read until one is, so a long night loses none.

*As built* (`SyncScheduler`), instead of the modes and the table above: one
interval the person chooses, 30 to 300 seconds, 90 by default. It is at least
300 seconds while the stream is up, twice as long while no window is visible,
and twice as long again while the system saves power. Only the account shown is
synced. The clock is looked at every 10 seconds; a jump of more than a minute
means the computer slept. That, and the network coming back
(`QNetworkInformation`), drops what was under way, reconnects the stream and
refreshes at once. After a 429 without `Retry-After` the host gets half the
requests for an hour.

### Backoff and etiquette

Unchanged from [Apple 08 §3](../../Apple/docs/08-notifications-sync.md), and it
matters more here, not less: a desktop client left open for a week against a
small instance can generate a great deal of traffic if this is wrong.

- Exponential backoff with full jitter on any failure, capped at 15 minutes.
- On 429, honour `Retry-After`; absent it, back off and halve the frequency for
  an hour.
- A per-host token bucket shared across accounts, so five accounts on one small
  instance behave like one.
- All sync stops for an account in `needs_reauthentication`.
- All sync stops when `QNetworkInformation` reports unreachable and resumes on
  the reachability signal, **not on a timer**.

## 4. Streaming

`StreamingClient`, one `QWebSocket` per account, living on the account's
network thread.

### Connecting

`GET {streamingUrl}/api/v1/streaming?stream=user`, token in the
`Authorization` header ([02 §7](02-server-api.md)). Subscribed streams: `user`,
plus `user:notification` where the server offers it. Public and hashtag streams
are not subscribed — a mode that is not on screen does not need a socket.

### Staying connected

- **Heartbeat.** A `ping` every 30 s; no `pong` within 10 s closes the socket
  and reconnects. Mastodon also sends a `:thump` comment frame, which resets the
  receive deadline.
- **Reconnect** with exponential backoff and full jitter: 1 s, 2 s, 4 s … capped
  at 60 s. After **five** consecutive failures the account falls back to
  polling, the [05 §11](05-core-ui.md) indicator appears, and the reason is
  logged. A streaming re-probe runs at the next capability refresh.
- **Reconnection is a gap, not a resume.** A socket that has been down has
  missed events, and the app does not know how many. On reconnect it issues a
  `min_id` fetch from the newest cached entry for the visible timeline and for
  notifications, and applies the gap rules in [04 §3](04-data-model.md) — a full
  page means a gap marker, not a silent join. **Treating a reconnect as a resume
  is how a client grows invisible holes**, and it is the most likely way this
  path goes wrong.
- The socket closes on quit and on the account being signed out; it stays open
  when the window is merely unfocused or minimised, except in Battery Saver.

### Events

| Event | Effect |
|---|---|
| `update` | Decode; insert into the home `timeline_entry` set; the "N new posts" pill counts it. **Never scrolls the list.** |
| `delete` | Remove the `status` row and every `timeline_entry` pointing at it, in every mode. |
| `status.update` | Replace the `status` row in place, keeping timeline positions, mark edited. |
| `notification` | Insert; raise a desktop notification per §5; update the badge. |
| `notifications_merged` | Refetch the grouped notifications head. |
| `filters_changed` | Refetch filters and re-render; no timeline reload. |
| anything else | Log at debug, ignore. |

Every payload decodes through the same lossy decoders as a REST response
([04 §2](04-data-model.md)). A malformed event is dropped and counted, never
fatal — a socket that dies on one bad status is worse than one that skips it.

**Rate.** A busy federated timeline can deliver several `update` events per
second. Events are coalesced in a 250 ms window and applied as one batch of
model insertions, so a lively timeline does not become a lively CPU.

*As built:* one `user` stream, which carries the notifications too. A reconnect
reads the head of My Feed and the notifications cold, and the gap rules do the
rest. `announcement` events refetch the announcements. Posts are applied one by
one, without the 250 ms window, since each costs about 2 ms; notification
events within half a second are read together.

## 5. Desktop notifications

The app raises its own from what streaming or polling finds, through
`AlohaPlatform::NotificationService` ([01 §7](01-architecture.md)).

| Platform | Backend | Notes |
|---|---|---|
| macOS | `UNUserNotificationCenter` | Requires a signed, bundled app; an unsigned development build silently gets nothing, which the dev docs say out loud. Actions and inline reply supported. |
| Windows | WinRT `ToastNotification` | Requires an AUMID, which the installer's Start Menu shortcut carries. A copy run from the zip has none and uses the row below but one. |
| Linux | `org.freedesktop.Notifications` over QtDBus | Actions where the daemon advertises `actions`; inline reply where it advertises `inline-reply` (GNOME does, several do not). Capabilities are queried once at startup and the UI offers only what is there. |
| any | `QSystemTrayIcon::showMessage` | The fallback when the above is unavailable. No actions, no reply. |

Behaviour, following [Apple 08 §5](../../Apple/docs/08-notifications-sync.md):

- Categories: `mention`, `reply`, `favourite`, `reblog`, `follow`,
  `follow_request`, `poll`, `status`, `update`, `moderation_warning`,
  `severed_relationships`. Each individually toggleable per account.
- Content: the author's display name and avatar from the image cache, the status
  text truncated, and the account's handle in the body when more than one
  account is signed in.
- Grouping by conversation where the platform supports a thread identifier.
- Urgency: normal for mentions and direct messages, low for favorites, boosts
  and follows. On Linux this is the `urgency` hint; on Windows the toast
  scenario; on macOS the interruption level.
- Actions where available: Reply (with inline text), Favorite, Boost, Open.
  Activating one routes through `RouteResolver` like any other entry point
  ([09 §9](09-platforms-integrations.md)).
- **Deduplicate ruthlessly.** A notification is raised at most once per
  `server_id`; `notification.raised_locally` persists the fact across restarts.
  Grouped (v2) notifications raise one desktop notification per group and
  replace it in place as the group grows, using the same tag/identifier.
- **Quiet hours**: a user-set window during which nothing is raised and the
  badge still updates. It follows the system Do Not Disturb where the platform
  exposes it, and the app's own window otherwise.
- **Do not raise for what is on screen.** A mention that arrives while its
  conversation is open and the window is focused updates the view and raises
  nothing. This is a desktop-specific rule and it is the difference between
  useful and irritating.
- The badge is the unread **group** count where v2 is available, capped at 99 by
  the server, and is drawn on the dock icon (macOS), the taskbar overlay
  (Windows) and the launcher entry (Linux, where the desktop supports it) as
  well as in the tray.

*As built* (Batch 4, G65; `DesktopNotifier`, `DesktopController`):
- Every first page of notifications the session reads — a poll, a refresh,
  the socket's nudge — is offered to `DesktopNotifier::decide`, a pure
  function, before reading it on screen moves the marker.
- **Nothing is decided before the server's notifications marker is known**,
  and nothing at or below it is raised (read elsewhere is not news; Android's
  rule). Nothing created before this computer signed in to the account, and
  nothing older than 12 hours, is raised: they are settled silently, so a
  first sign-in or a long night is not a burst (Apple's rule).
- Raised at most once per id (the group key in v2), kept in
  `notification.raised_locally` with the group's size, pruned after 30 days;
  a group that grew is raised again under the same key, replacing it.
- Switched off — all ("Show desktop notifications") or the kind — and **on
  screen** (Activities, or the post's thread, in the focused window) are
  settled silently. Quiet hours and **Pause notifications for an hour** hold
  instead: what is still unread when they end is raised then. The badge counts
  throughout. The policy acts on the server, which leaves what it holds back
  out of the page.
- **Keyword filters** (`FilterEvaluator`, shared with the timelines; the
  synced filters and the server's `filtered` verdict): a post one hides has no
  row in Activities or the tray and raises nothing; one a filter warns about
  reads "Filtered: <its name>".
- More than four at once become one: "6 new activities", opening Activities.
- Title: the row's summary. Body: the post's text (its content warning, when
  it has one), at most 200 characters; for a follow, the handle. Urgent
  (sound, active interruption, urgency 1): mentions, follow requests,
  moderation warnings; everything else quiet. Thread: the post's id.
- A click opens the post (it paints at once from Activities), the person for
  a follow, the year in review, the moderators' window for a report, or
  Activities for a follow request, a warning, lost follows and the summary.
  In Activities a warning and lost follows open a sheet that explains them
  (`NotificationEventDialog`), and a request is answered in its row. Mastodon
  sends their details (`moderation_warning`, `event`, `report`,
  `annual_report`); Nextcloud Social names the kind only.
  The target names the account it was raised for; a click after a switch goes
  there first.
- **Buttons** (`NotificationResponder`): Reply, Favorite, Boost and Mark as read on
  a mention (no Boost where only its people can read the post), Mark as read
  on everything else. They work without opening a window, and as the account
  the notification came for, with a client of its own. A reply names the
  people in the post, is never more public than it and keeps its content
  warning; with nothing typed it opens the thread. One that cannot be sent is
  kept in Drafts and handed back in a notification. macOS: a category per set
  of buttons; Linux: `Notify`'s actions, with a text field where the daemon
  advertises `inline-reply`; Windows: a toast's `<actions>` with an `<input>`
  for the reply. A copy run from the zip gets the tray balloon, without buttons.
- **Delivery** (`NotificationDelivery`), per account: as they arrive; favorites,
  boosts and follows as one notification an hour; or everything but mentions
  in a digest at up to four hours of the day. What waits is not settled, so it
  survives a restart while it is on the first page and is dropped once read
  elsewhere; with a digest the 12-hour limit is 48. A digest hour the computer
  slept through is made up for, one inside quiet hours comes when they end.
  This is the app's own; what the server mails or pushes is its setting.
- Not built:
  Android's "Get notifications from", the account's handle as a subtitle
  (only the showing account polls, so other accounts are not counted), following the system's Do Not Disturb, withdrawing
  a notification once read, and a filtered Activities list still decides only
  from the page it reads.
- **macOS needs a bundle.** A bare executable (the test binaries, a
  developer's `bin/alohasocial` without its `.app`) gets no
  `UNUserNotificationCenter` at all, and Settings says so. The `.app` the
  build makes is only ad-hoc signed by the linker; whether macOS delivers to
  it has not been tried (no notification was posted on the developer's Mac).
  Permission is asked the first time one is about to be shown.
- The badge (Dock, taskbar overlay, launcher entry, and a dot on the tray
  icon) is the unread count while signed in, 0 otherwise.

## 6. What replaced background refresh

The Apple app has `BGAppRefreshTask` and `BGProcessingTask` because iOS
suspends it. Nothing here does.

- **While running**, sync is continuous per §3.
- **While not running**, nothing happens. There is no background service, no
  launch agent, no scheduled task. An app that is not open does not notify, and
  the app says so where it matters: the "Start at login" and "Close to tray"
  settings in Settings → Desktop are the honest answer for a person who wants
  notifications all day, and their description says exactly that.
- **Maintenance** — cache sweeping, image cache eviction, the monthly `VACUUM`
  — runs on the store thread 60 seconds after launch and after each successful
  full refresh, budgeted per [04 §4](04-data-model.md) so it never stalls the
  UI.

Refusing to install a background service is a decision, not an omission. A
fediverse client that runs a daemon to poll servers while the person is not
using it is spending their battery and their instance's capacity on something
they did not ask for.

## 7. Markers and read state

Unchanged from [Apple 08 §7](../../Apple/docs/08-notifications-sync.md).

- `GET /api/v1/markers?timeline[]=home&timeline[]=notifications` on launch and
  on window focus.
- `POST /api/v1/markers` when the person scrolls past unread content, debounced
  to at most once per 10 seconds and once on quit.
- **A marker never moves backwards.** The server enforces it and so must the
  client, so a laptop that is behind cannot un-read what a phone has read. With
  the Apple app on the same account this is not hypothetical: the two clients
  are each other's second device.
- The marker drives the "N new posts" pill, the sidebar's unread dot, and the
  badge.

*As built* (Batch 3, G15/G68; `SessionController`):
- Read at sign-in and on launch: the cache's copy first, then the server's,
  the newer winning. Not yet re-read on window focus.
- **Home:** the list reports the post at the top of the view a second after
  scrolling stops (`markReadUpTo`); the marker follows it forward only and is
  sent 3–10 s later (never more than once per 10 s), and at once when the app
  goes to the background (`flushMarkers`). It places **"You're caught up"**
  above the post it stood on when the visit began; that line stays put for
  the visit. The pill is driven by held posts, not by the marker. Restoring
  the scroll position from it is not built (G10).
- **Notifications:** opening Activities (the unfiltered list) moves the
  server's marker to the newest notification, which clears the badge; rows
  newer than the marker as it was stay tinted ("New" to a screen reader), with
  "You're caught up" under the last of them, until **Mark all as read** or the
  next visit. A filtered list never moves the marker.
- A server that answers 404/405/501 to markers keeps them on this computer only
  and is not asked again for that session. One without `unread_count` gets
  Apple's fallback: the badge counts the loaded rows above the marker.
- Nothing moves the notifications marker until the server's has been read, so a
  phone's newer marker is never overwritten unseen.
- Batch 4: Activities reads its rows only while its window is **focused**
  (Batch 3 used "visible"), so a window left open behind others still raises
  desktop notifications and keeps the badge.

## 8. Sync correctness rules

Unchanged from [Apple 08 §8](../../Apple/docs/08-notifications-sync.md), with
one added for the socket.

1. **Never insert a status into a timeline without an anchor.** Every fetch is
   either a cold load of the head, or `max_id` from the oldest entry or a gap.
   Anything else risks an invisible gap.
2. **A full head page that shares no post with the cache means there may be
   more** — insert a gap marker rather than joining.
3. **Deletions** remove the `status` row and every `timeline_entry` pointing at
   it.
4. **Edits** replace the row in place, keeping timeline positions, and mark it
   edited.
5. **Optimistic local actions** (favorite, boost, bookmark, follow) write
   immediately, carry a pending flag, and are reconciled against the server's
   response. A failure reverts and explains.
6. **One refresh in flight per timeline key.** A second request coalesces onto
   the first.
7. **A streaming reconnect is a refresh, never a resume.**
   Rule 2 applies to what it returns. See §4.

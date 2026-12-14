# 02 — Server API contract

> **This document is a port, not a rewrite.**
> [Apple 02](../../Apple/docs/02-server-api.md) is the authoritative statement of
> what Nextcloud Social serves, which extensions exist, what the hard limits are,
> and the full endpoint inventory. It is a server contract and the client
> language does not change it.
>
> This document records only what is **different here**, plus the parts a C++
> implementer needs restated because the Swift shapes do not carry over.

## 1. What Nextcloud Social serves

Unchanged. See [Apple 02 §1](../../Apple/docs/02-server-api.md) and §2 for the
extension inventory: timeline narrowing (`only_media`, `only_video`,
`only_news`), the video ladder and `/media/playlist/{nid}`, the Pixelfed and
PeerTube route translations, stories, `POST /api/v1/media/from-file`, the
sensitive-media reading preference, reactions, quotes, interaction policy.

## 2. Hard limits

Unchanged. See [Apple 02 §3](../../Apple/docs/02-server-api.md). Read them from
`/api/v2/instance` at runtime rather than hardcoding: `max_characters`,
`characters_reserved_per_url`, `max_media_attachments`, `image_size_limit`,
`video_size_limit`, the poll bounds, and the pagination cap of 50.

## 3. Capability detection

The detection **order and rules** are unchanged from
[Apple 02 §4](../../Apple/docs/02-server-api.md), including the rule that
governs everything:

> **A capability that cannot be determined is treated as absent. The app must be
> fully usable with every flag false.**

The struct, in this language:

```cpp
struct ServerLimits { /* see Apple 02 §3 */ };

struct ServerCapabilities {
    QUrl    apiBase;                   // resolved; see 03 §2
    QString softwareName;              // nodeinfo; "nextcloud social", "mastodon", …
    QString softwareVersion;
    std::optional<int> mastodonApiVersion;

    // Transport
    std::optional<QUrl>    streamingUrl;     // instance.urls.streaming_api, absent when {}
    std::optional<QString> webPushVapidKey;  // absent when ""   — read, never used; see 08 §6

    // Mastodon 4.x surfaces
    bool groupedNotifications = false;
    bool notificationPolicy   = false;
    bool filtersV2            = false;
    bool editHistory          = false;
    bool translation          = false;       // configuration.translation.enabled
    QHash<QString, QStringList> translationLanguages;

    // Nextcloud Social extensions
    bool onlyMediaFilter = false;
    bool onlyVideoFilter = false;
    bool onlyNewsFilter  = false;
    bool hlsLadder       = false;            // latched on first hls_url sighting
    bool watchPositions  = false;            // /api/v1/videos/continue
    bool stories         = false;
    bool collections     = false;
    bool emojiReactions  = false;
    bool quotePosts      = false;
    bool mediaFromNextcloudFiles = false;
    bool preferencesWrite = false;           // PUT /api/v1/preferences

    ServerLimits limits;

    // Desktop-only, not from the Mastodon surface
    bool nextcloudConnected = false;         // Login Flow v2 app password held; 03 §8
};
```

Computed once per account at sign-in, refreshed on launch and every 24 h,
persisted in the `account.capabilities_json` column. Never inferred from a
hostname.

### One addition to the detection routine

`streamingUrl` is **probed, not merely read**. The Apple app could afford to
trust `instance.urls.streaming_api`, because a phone treats streaming as an
optional upgrade over a polling baseline. Here streaming is the primary path
([08 §2](08-notifications-sync.md)), so a wrong answer is the difference between
a live app and a dead one.

After reading the URL, issue `GET {streamingUrl}/api/v1/streaming/health` with a
3-second timeout. A 200 sets the flag. Anything else — including a timeout, a
502 from a reverse proxy that does not forward upgrades, and a TLS failure —
leaves it false and the account runs on polling. Re-probed on each capability
refresh and after five consecutive socket failures.

This catches the common self-hosted misconfiguration where a server advertises a
streaming URL that its own reverse proxy will not upgrade.

### Read from the instance, Batch 3

`configuration.timelines_access.live_feeds.{local,remote}` (Mastodon 4.4:
`public`, `authenticated`, `disabled`) becomes `localFeedAccess` /
`remoteFeedAccess`, refreshed on launch with the break reminder's limit. Absent
— every older Mastodon and Nextcloud Social — means public. Local or Global is
offered unless switched off, or kept to members and nobody is signed in
(`ServerCapabilities::feedSourceAvailable`). Android reads the same field.

Routes that may be missing are not probed up front; their first 404 is the
answer: markers (kept locally, not asked again), `notifications/unread_count`
(the badge counts rows above the marker), announcements (none shown),
`/api/v2/notifications` (v1, as before).

## 4. Pagination

Unchanged from [Apple 02 §5](../../Apple/docs/02-server-api.md), and the rules
are worth repeating because they are where clients go wrong:

- The `Link` header is the only cursor. **Follow the URL; do not rebuild it** —
  every filter the caller sent survives into it, which is how `only_video`
  paging works for free.
- A page shorter than `limit` is the last one.
- Routes with no `Link` header, paged manually or not at all: `/api/v1/blocks`,
  `/api/v1/mutes`, `/api/v1/scheduled_statuses`, remote follower collections.
- `/api/v1/followed_tags` pages on the followed-tag row id, not a status id.
- `/api/v1/notifications` can return a short page while more remain. **Trust the
  header, not the count.**

The parser is in-tree (`aloha::network::parseLinkHeader`) and is tested against
every documented form plus absent, malformed and single-rel, per
[12 §2](12-conventions-quality.md).

```cpp
template <typename T>
struct Paginated {
    QList<T> items;
    std::optional<QUrl> next;
    std::optional<QUrl> prev;
    int decodeFailures = 0;   // elements the LossyArray dropped; logged, never fatal
};
```

## 5. Errors

Unchanged in behaviour from [Apple 02 §6](../../Apple/docs/02-server-api.md).
The typed shape:

```cpp
struct ApiError {
    enum class Kind { Transport, Http, Decode, Cancelled, RateLimited, Unauthorised };
    Kind kind;
    int httpStatus = 0;
    QString serverMessage;              // the body's "error" field, verbatim
    std::optional<QString> errorDescription;
    std::optional<std::chrono::seconds> retryAfter;
};
```

Presentation rules, which are product rules and not implementation details:

- A **422**'s `error` string is shown verbatim after a lead-in. The server knows
  why it refused; paraphrasing loses that.
- A **401** marks the account `needs_reauthentication`, pauses its sync and its
  send queue, and prompts. It never discards anything.
- A **429** honours `Retry-After`; absent it, backs off and halves the frequency
  for an hour.
- A **404** on a route that should exist triggers at most one API-base re-probe
  per hour ([03 §2](03-auth-and-accounts.md)).
- A transport failure over cached content is an inline banner, never a dialog.

## 6. Endpoint inventory

Unchanged. [Apple 02 §7](../../Apple/docs/02-server-api.md) lists every route the
app calls and, as usefully, the ones the server serves that it deliberately does
not.

Two notes for this implementation:

1. **Endpoints are declared once**, as static factory functions on namespaced
   structs, and the inventory in Apple 02 §7 is the checklist the declarations
   are reviewed against. A route reachable only by string concatenation at a call
   site is a defect.

3. *Batch 3 added* `Endpoint::announcements` (list, dismiss, add and remove a
   reaction, the emoji percent-encoded into the path) and started calling
   `misc::markers` / `misc::setMarkers` and `timelines::pub(true)`.

2. **`Endpoint::statusExtras::dislike` exists and is never called**, exactly as
   on Apple. A federated PeerTube video carries `dislikes_count`; the server
   publishes the field and wires `DislikeService` to no controller. The count is
   displayed, the button does not exist, and the endpoint waits for the day the
   route appears.

## 7. Streaming

The one surface this document adds. Nextcloud Social serves no streaming API
today ([Apple 08 §1](../../Apple/docs/08-notifications-sync.md)); Mastodon does,
and a desktop client should use it.

```
GET {streamingUrl}/api/v1/streaming?stream=user
    Authorization: Bearer …           ← preferred
```

- The token goes in the **`Authorization` header**, not in the query string.
  `QWebSocket` supports request headers via `QNetworkRequest`, and a token in a
  URL lands in proxy logs. `?access_token=` is the documented fallback for
  servers that reject the header, tried once after a 401.
- Streams subscribed: `user` (home timeline plus notifications), and
  `user:notification` where the server offers it. Public and hashtag streams are
  **not** subscribed — a mode that is not on screen does not need a socket.
- Events handled: `update`, `delete`, `status.update`, `notification`,
  `notifications_merged`, `filters_changed`. Anything else is logged at debug
  and ignored.
- Every event's payload is decoded through the same lossy decoders as a REST
  response. A malformed event is dropped, not fatal.

Reconnection, the polling safety net underneath, and what happens when the
socket goes silent are specified in [08 §4](08-notifications-sync.md).

## 8. Wellbeing: the break reminder's length

How long a person may use the app before it suggests a break is **their own
setting**, per account — not an administrator's (wellbeing contract,
revision 2; [05 §12](05-core-ui.md) for the screen and the timing). The
instance documents carry nothing for it.

On an **Aloha Social** server it is a per-user preference, the same on every
device:

| Route | Shape |
|---|---|
| `GET /api/v1/preferences` | gains `"wellbeing:break_reminder_minutes": 30` — integer, 0 = off, 30 when never chosen |
| `GET /api/v1/social/break_reminder` | `{"minutes": 30}` |
| `PATCH /api/v1/social/break_reminder` | body `{"minutes": 45}` (JSON), answers `{"minutes": 45}`; 0–1440, anything else 422 |

```cpp
struct Preferences {                     // aloha::models, GET /api/v1/preferences
    std::optional<int> breakReminderMinutes;   // absent on every other server
};
std::optional<int> readBreakReminderAnswer(const QJsonObject&);   // {"minutes": N}

Endpoint::instance::preferences();              // GET  api/v1/preferences
Endpoint::wellbeing::breakReminder();           // GET  api/v1/social/break_reminder
Endpoint::wellbeing::setBreakReminder(minutes); // PATCH, {"minutes": N}
```

- **Only a number counts.** An absent key, a `null` or a string decode as
  absent — never as off and never as the default — because absence is the
  signal that this server does not keep the setting.
- **Deciding where it lives:** the key in the preferences document means the
  server holds it. Without the key, `GET /api/v1/social/break_reminder`
  settles it: an answer means the server, a 404 (or 405) means the device. A
  transport failure or a 5xx decides nothing — what was known before stays,
  so going offline does not move a person's setting off their server. The
  answer is remembered per account.
- **Any other server** (Mastodon, GoToSocial, …): the choice stays on the
  device, per account, default 30. Nothing is sent.
- Writes are optimistic and reverted on refusal; see [05 §12](05-core-ui.md).

`MockServer` serves the preference and the route on the Nextcloud flavours
(default 30, `setBreakReminderMinutes()`), 404s the route elsewhere, can refuse
writes (`setRefuseBreakReminderWrites()`), and records the verb and body of
the last request (`lastRequestMethod()`, `lastRequestBody()`).


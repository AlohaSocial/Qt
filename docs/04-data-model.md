# 04 — Data model

## 1. Two layers

**Wire types** (`AlohaModels`) are plain structs mirroring the server's entities
exactly. Value semantics, immutable by convention, never stored directly.

**Persisted rows** (`AlohaStore`) are SQLite tables. They are derived from wire
types, carry an `account_id`, and hold only what the app needs to render offline
and to page.

Views bind to models backed by the store. The network layer produces wire types.
Repositories convert between them. Nothing else does.

This is [Apple 04 §1](../../Apple/docs/04-data-model.md) with SwiftData replaced
by SQLite. The replacement is not a downgrade: SwiftData's value here was a
schema, a migration mechanism and a change-notification path, and all three are
specified below.

## 2. Decoding rules

**Unchanged and load-bearing.** Nextcloud Social is a partial implementation and
other servers are forks of forks; a strict decoder fails on real data. Every
rule below is [Apple 04 §2](../../Apple/docs/04-data-model.md)'s rule.

1. **A malformed entity must never fail its page.** Arrays decode
   element-by-element through `lossyArray<T>()`, which collects successes,
   counts failures and logs them. A timeline page with one bad status shows
   nineteen.

   ```cpp
   template <typename T>
   QList<T> lossyArray(const QJsonArray& a, int* failures = nullptr);
   ```

2. **Every optional in Mastodon's documentation is optional here**, plus the
   known real-world cases:
   - `Account.avatar` may be `""` on Nextcloud Social — `Person::exportAsLocal()`
     falls through to a possibly-empty stored value. Decode as `QString`, treat
     empty as "no image", never fail the account.
   - `Status.poll` is present-or-null on Nextcloud Social and may be absent
     elsewhere.
   - `MediaAttachment.meta` is an object, never a list, on Nextcloud Social —
     but decode defensively against servers that send `[]`.
   - `Instance.urls`, `.stats`, `.configuration` are objects, never `[]`, on
     Nextcloud Social. Other servers are less careful.

3. **Unknown enum cases decode to an `Unknown` variant holding the raw string**,
   never an error. `Visibility`, `NotificationKind`, `AttachmentKind`,
   `FilterAction`, `FilterContext`. A notification kind the app does not know
   renders as a generic row with the account and a timestamp: it never crashes
   and never disappears silently without a log line.

4. **Ids are `QString`, always, everywhere**, even where a server sends numbers.
   The shared reader accepts both. Nextcloud Social uses numeric `nid`s;
   Mastodon uses snowflake strings. **Never parse an id as an integer for
   ordering** — and in C++ never as `int`, where a snowflake overflows silently.

5. **Dates** are ISO 8601 with fractional seconds optional. One shared reader
   handles both forms plus Unix seconds as strings
   (`/api/v1/instance/activity` keys weeks that way). `QDateTime::fromString`
   with `Qt::ISODateWithMs` first, `Qt::ISODate` second, then the integer path.

6. **HTML is not decoded at decode time.** `Status.content` stays a `QString`.
   Parsing happens lazily, off the GUI thread, cached by content hash
   ([01 §3](01-architecture.md)).

A `DecodeError` carries the JSON pointer of the offending field and the reason.
It is logged at debug with the pointer public and the value private, never
shown to the person.

## 3. SQLite schema

One database file at
`QStandardPaths::AppDataLocation/aloha-social.sqlite`, opened with:

```sql
PRAGMA journal_mode = WAL;        -- concurrent readers during a write
PRAGMA synchronous  = NORMAL;     -- WAL makes FULL unnecessary for a cache
PRAGMA foreign_keys = ON;
PRAGMA busy_timeout = 5000;
PRAGMA temp_store   = MEMORY;
```

One write connection on the store thread; read connections per worker, opened
`QSqlDatabase::addDatabase` with distinct connection names. **A `QSqlDatabase`
is not thread-safe and is never passed between threads** — the pool hands out
connections by thread id and asserts on misuse.

```sql
CREATE TABLE account (
    id                     TEXT PRIMARY KEY,      -- client-generated UUID
    instance_host          TEXT NOT NULL,
    api_base               TEXT NOT NULL,
    handle                 TEXT NOT NULL,         -- alice@cloud.example
    display_name           TEXT NOT NULL,
    avatar_url             TEXT,
    header_url             TEXT,
    server_account_id      TEXT NOT NULL,
    capabilities_json      TEXT NOT NULL,
    settings_json          TEXT NOT NULL,
    needs_reauthentication INTEGER NOT NULL DEFAULT 0,
    sort_index             INTEGER NOT NULL,
    added_at               INTEGER NOT NULL
);

CREATE TABLE status (
    account_id        TEXT NOT NULL REFERENCES account(id) ON DELETE CASCADE,
    server_id         TEXT NOT NULL,
    uri               TEXT NOT NULL,
    url               TEXT,
    created_at        INTEGER NOT NULL,
    edited_at         INTEGER,
    content           TEXT NOT NULL,     -- raw HTML
    plain_text        TEXT NOT NULL,     -- derived at write time; search + a11y
    spoiler_text      TEXT NOT NULL DEFAULT '',
    visibility        TEXT NOT NULL,
    sensitive         INTEGER NOT NULL DEFAULT 0,
    language          TEXT,
    replies_count     INTEGER NOT NULL DEFAULT 0,
    reblogs_count     INTEGER NOT NULL DEFAULT 0,
    favourites_count  INTEGER NOT NULL DEFAULT 0,
    favourited        INTEGER NOT NULL DEFAULT 0,
    reblogged         INTEGER NOT NULL DEFAULT 0,
    bookmarked        INTEGER NOT NULL DEFAULT 0,
    pinned            INTEGER NOT NULL DEFAULT 0,
    muted             INTEGER NOT NULL DEFAULT 0,
    in_reply_to_id    TEXT,
    in_reply_to_account_id TEXT,
    reblog_of_id      TEXT,              -- another status.server_id
    quote_of_id       TEXT,
    author_json       TEXT NOT NULL,
    attachments_json  TEXT,
    mentions_json     TEXT,
    tags_json         TEXT,
    emojis_json       TEXT,
    card_json         TEXT,
    poll_json         TEXT,
    reactions_json    TEXT,
    content_kind      TEXT NOT NULL,     -- text|photo|video|short|audio|news; see 06 §4
    primary_media_aspect   REAL,
    primary_media_duration REAL,
    cached_at         INTEGER NOT NULL,
    PRIMARY KEY (account_id, server_id)
) WITHOUT ROWID;

CREATE INDEX status_by_time ON status(account_id, created_at DESC);

CREATE TABLE timeline_entry (
    account_id       TEXT NOT NULL REFERENCES account(id) ON DELETE CASCADE,
    timeline_key     TEXT NOT NULL,   -- "home", "public:local", "tag:qt", "mode:video", …
    status_server_id TEXT NOT NULL,
    position         INTEGER NOT NULL,  -- monotonically decreasing insertion order
    inserted_at      INTEGER NOT NULL,
    is_gap_marker    INTEGER NOT NULL DEFAULT 0,
    PRIMARY KEY (account_id, timeline_key, status_server_id)
) WITHOUT ROWID;

CREATE INDEX timeline_order ON timeline_entry(account_id, timeline_key, position DESC);

CREATE TABLE notification (
    account_id       TEXT NOT NULL REFERENCES account(id) ON DELETE CASCADE,
    server_id        TEXT NOT NULL,     -- v1 id, or v2 group_key
    is_group         INTEGER NOT NULL DEFAULT 0,
    kind             TEXT NOT NULL,
    created_at       INTEGER NOT NULL,
    group_count      INTEGER NOT NULL DEFAULT 1,
    sample_accounts_json TEXT NOT NULL,
    status_server_id TEXT,
    dismissed        INTEGER NOT NULL DEFAULT 0,
    seen             INTEGER NOT NULL DEFAULT 0,
    raised_locally   INTEGER NOT NULL DEFAULT 0,   -- desktop-notification dedup; 08 §5
    PRIMARY KEY (account_id, server_id)
) WITHOUT ROWID;
```

*As built:* every column `TimelineRepository` writes is read back, a boost's
target is reattached through `reblog_of_id`, and a deleted post takes the boosts
of it with it; after a block or a mute the account's posts are removed by
`author_json`'s id. Schema 3 added what used to get lost on the way through
the cache — the quoted post and its state, reactions, a post's event and the
app it was written with — and an index on `reblog_of_id`. A page is written
and read with a handful of statements, not several per post.

Plus, with the same shape and the same `account_id` cascade: `draft`
([07 §5](07-composer.md)), `marker`, `watch_position`
([06 §3](06-media-modes.md)), `story` (TTL ≤ 24 h), `relationship`, `filter`,
`instance`, `search_history`, and `schema_meta`.

Full-text search over `plain_text` is an FTS5 external-content table
(`status_fts`) kept in sync by triggers. It is dropped and rebuilt on any
migration that touches `status`, because a stale FTS index is worse than none.

### Why `timeline_entry` is separate from `status`

Unchanged from Apple, and it is the reason the cache is correct: a status
appears in several timelines and must be stored once; ordering is per-timeline;
deleting one timeline's cache must not delete statuses another still shows.
`position` comes from a per-timeline descending counter rather than from
`created_at`, because boosts sort by boost time and the server's order is
authoritative.

### Gap handling

**Unchanged, and the single most important correctness rule in the cache.**

When a refresh returns a full page (`limit` rows) and the newest cached entry is
older than the oldest row returned, insert a `timeline_entry` with
`is_gap_marker = 1` between them. The UI renders it as a "Load more" row;
activating it pages `max_id`/`min_id` inward until the gap closes.

> **Never silently join two disjoint ranges.** That produces a timeline with
> invisible holes, which is the single most common bug in clients of this kind.

*As built* (Batch 3, G14; `TimelineRepository`):
- **Disjoint means "shares no post".** `merge()` checks the page against the
  cached entries before writing; a full head page with no post in common gets
  the marker. Where a post belongs is decided by comparing ids by length and
  then as text, which needs no parsing.
- Every list reads its head **cold** (no anchor, `limit=40`), as Apple does,
  the media modes too, so a long absence shows the newest posts at once with a
  gap below them rather than catching up oldest-first one page per poll. (With
  `min_id` the server answers with the *oldest* posts after it.)
- A page also says what is no longer there: a cached post that lies within the
  page's range but not in it was deleted, and goes.
- A post from the stream goes in by its id. The first one after a start or a
  reconnect gets a gap below it, because nobody knows what was missed; the
  refresh that follows closes it.
- A media mode has no gap rows: it shows its list down to the first gap, and
  reading on fills it. Lists whose order is the server's own ("For you", a
  profile) are replaced by their first page.
- `entries()` returns the timeline with its gap rows; `TimelineModel` draws a
  gap as "Load the posts in between". `fillGap()` writes the page asked for
  with `max_id` = the post above and `since_id` = the post below into the hole
  (the entries above move up to make room). A short page, or one that reaches
  a post already cached, closes the gap; otherwise the marker moves down under
  the page. Filling from below (Apple's catch-up) is not built.
- `MergeResult::insertedIds` lists what was new, for the new-posts pill.
- The `marker` table now holds the last known home and notifications read
  markers (`marker()` / `setMarker()`), so the caught-up line can be drawn
  before the server answers, and kept on a server without markers.

### Change notification

SwiftData gave the Apple app `@Query`. Here, repositories emit a typed signal
after every committed write:

```cpp
struct StoreChange {
    enum class Scope { Timeline, Status, Notification, Draft, Relationship, … };
    Scope scope;
    QString accountId;
    QString key;                 // timeline_key, or status server_id
    QList<QString> affectedIds;
};
```

Models subscribe to the scopes they render and apply **deltas**, never a full
reload: `beginInsertRows`/`endInsertRows` for new entries, `dataChanged` for a
counter, `beginRemoveRows` for a deletion. A model that responds to a change by
re-running its query and calling `beginResetModel` loses scroll position, and
[05 §4](05-core-ui.md) forbids losing scroll position.

*As built:* there is no signal from the store. The session keeps the rows it
shows (`CachedEntries`), reads only the ids and the changed posts again, and
`TimelineModel` applies the difference. With 1,000 rows shown, a streamed post
costs 6 ms instead of 83 (debug build, `tst_SyncPerformance`).

## 4. Cache policy

Unchanged from [Apple 04 §4](../../Apple/docs/04-data-model.md), with the disk
figures adjusted for a machine that has disk:

| Data | Retention |
|---|---|
| Home timeline entries | newest 500 per account |
| Other timelines / modes | newest 200 per timeline key |
| Statuses | kept while referenced by any `timeline_entry`, thread cache or bookmark; orphans swept after 7 days |
| Notifications | newest 500 per account |
| Relationships | 24 h |
| Instance entity + rules | 24 h |
| Custom emojis | 24 h |
| 24-hour shorts (`story`) | until `expires_at`, hard ceiling 24 h from insert |
| Drafts | forever, until sent or deleted |
| Watch positions | mirrored from the server; local copy 30 days |
| Images on disk | LRU, **1 GB** default ceiling |
| Video cache | libmpv's own, **2 GB** ceiling, purged on low disk |

Sweeping runs on the store thread at launch and after each successful full
refresh, never on the GUI thread, budgeted at 2000 deletions per pass so it
cannot stall a launch. `VACUUM` runs at most monthly, on launch, only when the
free-page count exceeds a quarter of the file.

*As built* (`store::maintain`): a minute after the start, on a worker with its
own connection, in transactions of 200 rows. It runs `PRAGMA quick_check`,
trims lists to the figures above (never below what is on screen), drops lists
nobody opened for 30 days, and removes orphaned posts after 7 days except the
person's own, bookmarked ones and those a draft refers to. No `VACUUM`: the
freed pages are used again.

Settings offer "Clear cache" (media only) and "Clear all cached content"
(everything except accounts and drafts), both with a size readout computed on a
worker.

## 5. Migrations

- `schema_meta(version INTEGER)` holds the schema version. Each upgrade is a
  numbered C++ function applied inside one transaction; the version is written
  in the same transaction. A failure rolls back whole.
- JSON blob columns (`author_json`, `attachments_json`, …) are versioned
  independently: each carries a `"_v"` key. A blob whose version the app does
  not understand is discarded and refetched, never crashed on.
- **The cache is disposable.** Any migration that cannot be done cleanly drops
  every cached timeline, status and notification and refetches. It must never
  drop accounts, drafts or settings.

  > **Write the destructive path first and test it.** It is the safety net for
  > everything else, and it is the one path that must work on a database written
  > by a version nobody has any more.

- A database that fails to open at all — corruption, a partial disk — is moved
  aside to `aloha-social.sqlite.corrupt-<timestamp>` and recreated empty.
  Accounts are recovered from the credential store, which holds the tokens, and
  the person is told what happened in one sentence. The Apple app's rule against
  `fatalError("Could not create ModelContainer")` applies here to every
  `qFatal` in the store.

*As built:* only a file SQLite itself calls damaged is replaced; one that is
locked or can't be read is not. Damage found while the app runs is marked
(`.damaged`) and repaired at the next start. Accounts, settings and drafts are
copied out of the damaged file; where that fails the person signs in again. A
file written by a newer version is left alone and the session runs in memory.
These, a full disk and an unwritable folder are said in a banner above the
timeline.

## 6. Client-side filtering

Unchanged from [Apple 04 §6](../../Apple/docs/04-data-model.md). Server-side v2
filters are authoritative, and the app also applies them locally so cached
content stays consistent after a filter changes and before the next refresh.

- The `filter` table holds each filter's keywords, contexts, action
  (`warn`/`hide`) and expiry.
- Applied **at render time** in the timeline model, not at insert time — a
  filter that expires must stop hiding without a refetch.
- `hide` removes the row. `warn` collapses it behind the filter's title with a
  "Show anyway" control.
- Expired filters are ignored and swept.
- A `filters_changed` streaming event refetches and re-renders without a
  timeline reload.

## 7. What is never persisted

Tokens, client secrets and code verifiers (those are the credential store's, and
only the credential store's); the contents of the composer before it is saved as
a draft; search queries beyond the explicit, clearable search history, which
each account has for itself; and any
analytics of any kind — there are none. See
[11 §3](11-safety-privacy-distribution.md).

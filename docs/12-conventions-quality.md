# 12 — Conventions and quality bar

## 1. C++ conventions

- **C++23**, `-std=c++23` / `/std:c++latest`, no compiler extensions. Warnings as
  errors in CI for **every** target, not a chosen few — the Apple app learned
  that the narrower rule lets through exactly the warnings that matter, and the
  same is true of `-Wshadow` and `-Wunused-result` here.
- Warning set: `-Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor
  -Wold-style-cast -Wcast-align -Wunused -Woverloaded-virtual -Wconversion
  -Wsign-conversion -Wdouble-promotion -Wimplicit-fallthrough`, and `/W4 /permissive-`
  on MSVC.
- **No raw owning pointers.** `std::unique_ptr`, `std::shared_ptr`, or Qt parent
  ownership — and where Qt parent ownership is used, the parent is set in the
  constructor call, never later.
- **No `new` without a Qt parent or a smart pointer.** No `delete` at all.
- **`const` by default**, on locals, on parameters taken by reference, and on
  every member function that does not mutate.
- `std::expected<T, E>` for recoverable failure. **Exceptions are not used for
  control flow**; they are caught at the thread boundary and turned into an
  error value, because an exception crossing a Qt signal-slot connection is
  undefined.
- No `QObject` subclass without `Q_OBJECT`. No `Q_OBJECT` in a header that
  `moc` does not see — a link error at midnight is not a good use of anybody's
  evening.
- **No blocking calls on the GUI thread**: no `QEventLoop::exec()` below the top
  level, no `QThread::wait()`, no synchronous `QNetworkReply`, no SQL. A debug
  build asserts on the first two.
- Prefer `QStringView`/`std::string_view` parameters for read-only strings, and
  `QLatin1StringView` for literals compared against `QString`. `QStringLiteral`
  for stored literals.
- Value types are `Q_DECLARE_METATYPE`d and registered once, in one place per
  library.
- `// SPDX-License-Identifier: GPL-3.0-or-later` as the first line of every source file.

### Naming

- Types `UpperCamelCase`; functions and variables `lowerCamelCase`; members
  suffixed `_` (`m_` is not used); constants `kUpperCamelCase`; macros never.
- Namespaces `aloha::models`, `aloha::network`, … one per library, lower case.
- Interfaces name the capability (`ImageLoading`, `NotificationService`), never
  `IFoo` and never `…Interface`.
- **Wire types keep the server's word** (`Status`, `reblog`, `favouritesCount`);
  UI-facing strings use the product's word (post, boost, favorite). The
  translation happens once, in the view model. This is the Apple rule and it is
  what keeps the two clients' code comparable.
- Files are named for their primary type, one primary type per file.
- **Feature directories, not layer directories**: `Timeline/`, `Composer/`,
  `Shorts/`, each holding its QML, its view models and its helpers.

### QML conventions

- **Every QML file is in a QML module** declared with `qt_add_qml_module`, and
  every C++ type it uses is exposed with `QML_ELEMENT` — never
  `qmlRegisterType` at runtime, which defeats the compiler.
- **`qmlcachegen` and `qmlsc` run on every file, and `qmllint` is a CI gate.**
  A file that does not compile to C++ under `qmlsc` is a file with dynamic
  lookups in it, and those are the slow ones.
- **Typed properties everywhere.** `property int x`, never `property var x`.
  `var` is permitted only for a genuinely heterogeneous payload and carries a
  comment saying why.
- **No JavaScript in a delegate's binding path.** Formatting is a model role
  computed in C++. See [05 §4](05-core-ui.md).
- `id`s are lowerCamelCase and unique within a file; the root `id` is `root`.
- No `anchors` and `Layout` on the same item. No `GeometryReader`-style
  width-binding cycles — `qmllint`'s binding-loop check is a gate.
- Signal handlers are `onFoo:` with a typed parameter list, never the implicit
  injected parameters, which Qt 6 deprecated for good reason.

### Comments

Comment *why*, not *what*. Every non-obvious server workaround gets a comment
naming the behaviour it works around and, where possible, the route — the Apple
app's rule, and its example ports directly:

```cpp
// Nextcloud Social can send "" for avatar (Person::exportAsLocal falls through
// to a possibly-empty stored value), so read as QString and treat empty as
// absent rather than failing the whole Account.
```

## 2. Testing

Framework: **Qt Test** (`QTest`), one test binary per library, discovered by
CTest. No third-party test framework — Qt Test is in-tree, it knows about
signals, event loops and `QSignalSpy`, and adding doctest or Catch2 would be a
dependency bought for syntax.

`QSignalSpy` and `QTest::qWait` are used for asynchronous assertions;
`QTRY_COMPARE` for anything with a deadline. A test that calls `QThread::sleep`
is rejected in review.

### The shared contract corpus

`tests/contract/` is where "the same fixture JSON the Apple repository uses"
actually lives, and `tst_AlohaContract` replays it. It exists because the
requirement below is not satisfied by each client having a mock server: two
mocks written from this document agree with their own clients by construction
and with each other by coincidence.

Each payload sits next to an entry in `expectations.json` naming the
controller in `nextcloud/social` it came from and stating, as data, what a
correct decoder must produce. A fixture is never edited to make a test pass.

It earns its keep immediately: the fixture with an id above 2^53 caught
`readId` rendering `9007199254740993` as `…992`, because `QJsonValue::toDouble`
loses the last digit where `toInteger` does not. Nothing on a Nextcloud Social
instance would have shown it — its nids are small — and it would have silently
addressed the wrong post on any Mastodon server that sends snowflakes as
numbers.

The Apple side replaying the same corpus is the open item in
[14 §3](14-open-questions.md).

### Required coverage

The Apple table, ported, and the requirements are the same requirements because
they are about the server's data rather than the client's language:

| Area | Requirement |
|---|---|
| Wire-type decoding | Every entity, from **the same fixture JSON the Apple repository uses**, captured from a Nextcloud Social instance and from mastodon.social. Including the known-malformed cases: empty `avatar`, absent `poll`, `meta` as `[]`, ids as numbers and as strings. |
| `lossyArray` | A page with one bad element decodes the rest, and reports one failure. |
| `Link` header parsing | Every documented form, plus absent, malformed and single-rel. |
| API base discovery | Each candidate order, first-wins, all-fail, timeout, the cross-origin-redirect refusal, and the re-probe trigger. |
| OAuth | PKCE challenge derivation against RFC 7636's test vector, state validation, the no-`scope`-on-token rule, loopback redirect parsing with a pre-existing query string and with a fragment, and the port-exhaustion fallback. |
| `AlohaHTML` | A corpus of real status HTML: mentions, hashtags, custom emoji, nested formatting, malformed tags, entity edge cases, and a 50 KB pathological input with a time bound. Plus: **the produced StyledText must survive `Text` parsing without a warning**, asserted by rendering each case. |
| `ContentClassifier` | The short/photo/video/audio/news decision over the fixture corpus, including the missing-`meta` deferral path. |
| Timeline merge | Gap insertion, gap closing, no-duplicate insertion, position stability, deletion propagation. |
| **Streaming reconnect** | A socket dropped mid-stream and reconnected inserts a gap marker rather than joining. This is the new path and the most likely place to grow invisible holes. |
| Filters | `warn` vs `hide`, expiry, context matching. |
| Character counting | URL cost, spoiler inclusion, against both a 500- and a 5000-character server. |
| Capability detection | Each flag's detection path, the streaming health probe, and the "unknown means absent" rule. |
| Composer thread posting | Mid-thread failure leaves no duplicate and resumes correctly. |
| Idempotency | Same key on retry, new key on content change. |
| Image adjustments | The shader and the CPU path agree to within one level per channel over a reference image, for all eight filters ([07 §4](07-composer.md)). |
| Database migrations | Every version to every later version, plus the destructive path, plus opening a corrupt file. |
| The Aloha Directory's list | `tst_AlohaServerDirectory`, over signed lists in `libs/AlohaNetwork/tests/data/`: only a genuine, current list is shown. `tst_AlohaSignatureVerifier` has vectors of RFC 8032, each with every byte of the signature and the key changed. |
| Desktop notifications and presence | `tst_AlohaDesktop`: every rule of `DesktopNotifier` (marker, once per id, grown groups, backlog, stale, off, on screen, quiet hours, pause, the summary, words and targets), the model's insert-not-reset, a click's target, the badge, the tray menu, close to tray, follow requests and their failure, everyone in a group, and the login entries written to a temporary directory. Every platform service is a fake, so no notification, icon or login item reaches the person's system. |
| Post actions, links, sign-out | `tst_AlohaSession` drives `SessionController` against the mock: every action reaches the right route with the post's own id from every list and is put back on failure; a link is sent to the browser or resolved and opened; sign-out revokes the token; a 401 marks the account rather than signing it out; every visible menu item has a handler. Its credential store is in memory and its settings and cache are isolated, so it never touches the person's own. |

### Mock server

A `QNetworkAccessManager` subclass overriding `createRequest` and returning a
custom `QNetworkReply` — the direct analogue of the Apple app's `URLProtocol`
subclass, serving the same fixture corpus. It can be configured to behave as:

- Nextcloud Social with the root rewrite,
- Nextcloud Social **without** the rewrite (API only under `/index.php/apps/social/`),
- stock Mastodon 4.3,
- a server that 404s the extension routes,
- a server that rate-limits,
- a server that returns malformed entities,
- **a server that advertises streaming and serves it**, and
- **a server that advertises streaming and whose proxy refuses the upgrade** —
  the new configuration, and the one [02 §3](02-server-api.md)'s health probe
  exists for.

It records every request (method, URL, body, bearer, Idempotency-Key) for a
test to assert on, can refuse every bearer token with 401, can fail every
status action (and delete, block, mute, the edit history) and refuse a post
with 422. It serves a small thread tree (post 7) and a branch long enough to
fold (post 70), posting, link cards, edit history, who favorited and boosted,
pin / mute / delete, blocking and muting, and a poll read again.

Batch 3 added: a timeline that pages like a real one (`setTimeline` /
`addToTimeline`, honouring `max_id`, `since_id` and `min_id`, with boosts and
three kinds of reply), no network at all (`setOffline`), `timelines_access`,
markers (stored, or 404), notifications paged by id (v1 and v2, with an
unread count that follows the marker, or 404) and announcements (served,
dismissed, reacted to, or 404). `tst_AlohaTimeline` drives all of it.

Batch 4 added: a kind per notification (a follow or a request carries no
post), a `created_at`, v2 groups with their accounts, and follow requests with
authorize and reject (or a 500). `tst_AlohaDesktop` drives them.

Every configuration must produce a working app in the integration tests.
**The no-rewrite configuration is still the most important test in the suite.**

### UI tests

QML tests via `QtQuickTest`, plus a screen tour driven from C++ that walks the
main screens against the mock server and captures screenshots as a CI artefact.

The Apple app's hardest-won lesson applies here unchanged and is worth quoting:

> A test that only asks whether an element exists cannot see anything about how
> it looks. Where appearance is the behaviour — themes, contrast, a scrim over a
> photograph — something has to read the pixels.

So the tour includes **pixel assertions**: after choosing each theme, the mean
luminance of the composer's body area is sampled and must be under 0.25 for
Black and over 0.70 for Warm Light. Both directions, because "always dark"
passes a test that only checks Black and is just as wrong.

## 3. Accessibility

Non-negotiable, on every screen, verified before a feature is called done — and
honestly harder here than on Apple, which is a reason to specify it more
carefully rather than less.

- **Text scale** at every step from 0.8× to 2.0× ([05 §3](05-core-ui.md)).
  Layouts reflow rather than truncate; anything that must truncate is reachable
  another way. Tested at 2.0× on every screen.
- **Screen readers**: VoiceOver (macOS), Narrator and NVDA (Windows), Orca
  (Linux), all through Qt Accessibility. Every interactive element carries
  `Accessible.role`, `Accessible.name` and, where the name is not enough,
  `Accessible.description`.
  - A status row is **one** accessible element whose name reads
    "«author», «time ago», «content»", with the action row exposed through
    `Accessible.onPressAction` and named custom actions — not as six separate
    focusable children.
  - Media carries its alt text as the name, or "Image without a description"
    where there is none.
  - Lists report `Accessible.role: Accessible.List` with correct child counts,
    which a `ListView` with `reuseItems` does **not** do for free — the model's
    row count must be published explicitly.
- **Full keyboard access** is the baseline, not an accommodation. Every action
  reachable without a pointer, a visible focus ring on every focusable, a
  logical tab order, and `Esc` doing the obvious thing everywhere. Tested by a
  tour that drives each screen with keys alone.
- **No pointer-only actions.** Every hover-revealed control and every
  context-menu item exists in a keyboard-reachable menu too. This is what makes
  the Shorts interaction set acceptable, and it is the direct descendant of the
  Apple app's Switch Control rule.
- **Reduce Motion**, read from the OS ([05 §3](05-core-ui.md)): every transition
  has a cross-fade alternative; Shorts auto-advance and the favorite burst are
  disabled.
- **Increased contrast** honoured by the colour role definitions, which carry
  high-contrast variants for light and dark.
- **Differentiate without colour**: boost / favorite / bookmark states carry a
  shape change, not only a tint.
- **High-DPI** at 1×, 1.25×, 1.5×, 2× and mixed-DPI multi-monitor. A window
  dragged between a Retina display and a 1× display must not blur or relayout
  wrongly — Qt handles most of this and the image cache's target-size keys must
  include the device pixel ratio, which is the part that gets forgotten.

Automated checks: `qmllint`'s accessibility rules; `tools/check-keyboard.py`,
which fails when something answers a click but not the keyboard, or has no role
and name (`KeyboardPress` gives it all but the last two); and a tour that goes
round every mode with Tab and asserts that each stop has an `Accessible.name`. These catch omissions,
not quality; the manual pass in [13 Phase 8](13-implementation-plan.md) catches
the rest. The window suite also exercises keyboard and accessible-action
navigation at 2.0× text scale with high contrast and reduced motion, in light
and dark at compact and wide widths. Media name regression tests verify both
real descriptions and the explicit fallback for empty/whitespace-only alt text.
These tests run through Qt's real accessibility interfaces; they are not a
substitute for manual VoiceOver, Narrator/NVDA, and Orca verification.

## 4. Localisation

- **Qt Linguist** `.ts` files, one per library plus one for the app, compiled to
  `.qm` and embedded in the binary's resources.
- Every user-facing string goes through `tr()` in C++ and `qsTr()` in QML, with
  a `//:` translator comment explaining context. **No string literals in views**
  — a CI grep gate.
- Pluralisation through `%n` and Qt's plural forms, never string concatenation
  and never `count == 1 ? … : …`. Counts ("3 replies") are always plural-aware.
  Qt takes the singular from a translation only, so a source string written
  in its plural form ("%n minutes") needs its numerus entry in the English
  catalog, `app/i18n/alohasocial_en.ts`, which `main.cpp` installs first and
  unconditionally as the fallback beneath any other language.
- Dates and relative times through `QLocale`, never hand-built.
- Counts through `QLocale::formattedDataSize`-style compact notation, from one
  shared formatter.
- **English (`en`) complete and the development language.** No other language
  ships in 1.0, but the structure is complete so a translation is a pull request
  and nothing else. Nextcloud's Transifex is the intended route and the
  `.ts` layout is arranged for it.
- **RTL**: layouts use `LayoutMirroring.enabled: Qt.application.layoutDirection == Qt.RightToLeft`
  with `childrenInherit`, and anchors use `left`/`right` only inside a mirrored
  container. Directional icons have mirrored variants. Tested with
  `-platform …  -reverse`.
- Pseudolocalisation runs in CI over the screen tour to catch truncation and
  hardcoded direction.

## 5. Design system checks

A test target asserts:

- Every colour role resolves in light, dark, high-contrast light and
  high-contrast dark.
- Text-on-background contrast for every role pair meets WCAG AA — 4.5:1 for
  body, 3:1 for large text and UI components.
- The boost / favorite / bookmark tints remain distinguishable under simulated
  protanopia, deuteranopia and tritanopia.
- **The server-accent adjustment** ([05 §3](05-core-ui.md)) produces a 4.5:1
  colour or declines, over a corpus of real Nextcloud theming colours including
  Nextcloud's own default blue, which needs the adjustment.
- No QML file contains a colour literal outside `AlohaDesign`.

## 6. CI

`.github/workflows/ci.yml`, on every pull request and on `main`. Qt comes from
`aqtinstall`, pinned to a patch version; every action is pinned to a commit.

| Job | Runner | Does |
|---|---|---|
| Checks | `ubuntu-24.04` | An SPDX line in every source file (`tools/check-spdx.sh`), the desktop entry, the AppStream metadata. |
| Linux, oldest Qt | `ubuntu-24.04` | Qt 6.8.3 and GCC 13, the oldest the app promises to build with. |
| Linux, current Qt | `ubuntu-24.04` | Qt 6.10.3, the one the packages use, and `qmllint` (`tools/qmllint-gate.py`). |
| Linux, without libmpv | `ubuntu-24.04` | `ALOHA_WITH_MPV=OFF`. |
| Windows | `windows-2022`, `windows-2025` | MSVC, Qt 6.10.3, the pinned libmpv and OpenSSL. |
| macOS | `macos-15` | Apple Clang, Qt 6.10.3, Homebrew's libmpv. |

Each build job runs every suite offscreen, then starts the app once with
`--screenshot` and keeps the picture. Linux also runs the video suite on a real
OpenGL under Xvfb, which the offscreen platform does not have. Warnings are
errors on Linux and macOS; on Windows they are only shown so far.

`tools/check-keyboard.py` (§3) and `tools/check-text-format.py` run as tests: the
first fails on anything that only a pointer can press, the second on text from
elsewhere that could be drawn as markup.

`qmllint` cannot see the context properties `main.cpp` sets, so `unqualified`
and a few categories that follow from it are counted and do not fail. Any other
finding does.

Not there yet: `clang-format` and `clang-tidy`, a Clang build on Linux (Clang 18
has no `std::expected` with Ubuntu's library), the screen tour with pixel
assertions, and `qmlformat --check`.

The packages have a workflow of their own ([11 §7](11-safety-privacy-distribution.md)).

A pull request that fails any job does not merge. There are no exceptions for
"just a small change".

### What the gates caught

Three defects surfaced while building the first running window, none of which
a reading of the code would have found:

| Symptom | Turned out to be |
|---|---|
| `moc` reported *missing ')' in macro usage*, then *No relevant classes found*, and silently produced no meta-object | **moc mis-lexes `//` inside a raw string literal** as the start of a comment, swallowing the rest of the line including the closing `)"`. Any fixture with a URL in it destroys the enclosing class. JSON fixtures write `https:\/\/` (JSON decodes `\/` as `/`); HTML and other fixtures use ordinary escaped literals. |
| A test failed to compile at `auto forever = …` | `forever` is a Qt keyword macro (`#define forever for(;;)`) unless `QT_NO_KEYWORDS` is set. |
| The window opened with no rows, no colours and no spacing, and every `Theme.*` binding was `undefined` — but the singleton appeared correctly in the generated `qmldir` | **A QML file inside a subdirectory of its own module implicitly imports that subdirectory**, which exposes its siblings as plain composite types and bypasses the qmldir. The `singleton` declaration was therefore ignored and `Theme` resolved as a *type* rather than an instance. Fixed with `QT_RESOURCE_ALIAS`, which keeps the files in `qml/` on disk while serving them at the module root. |

Building the video gate, the network layer and the store found five more:

| Symptom | Turned out to be |
|---|---|
| The Phase 0 gate rendered a black rectangle while mpv reported `ready` and a advancing clock | `vo=libmpv` had no render context yet. QML set the source on `Component.onCompleted`, which runs **before** the scene graph creates the renderer, so mpv decided the file had no usable video output and played it as audio only. `loadfile` is now deferred until `mpv_render_context_create` succeeds. |
| Then it rendered a plausible-looking test pattern **upside-down** | `MPV_RENDER_PARAM_FLIP_Y` was set to 1. With `QQuickFramebufferObject` Qt already presents the FBO the way mpv writes it. A test pattern looks fine either way up, so the gate now compares its grab against an ffmpeg-decoded reference frame: error 9.8 correct, 127.0 flipped. |
| The whole network suite hung with no output | `ApiClient::instance()` called `QFuture::result()` on an unfinished future *inside* a continuation, blocking the thread that would have had to run the inner request. Reached only on the v2→v1 fallback path, which every non-root discovery candidate takes. |
| Every status write failed with `NOT NULL constraint failed` | A default-constructed `QString` is **null**, and `QSqlQuery` binds it as SQL NULL, which a `NOT NULL` column rejects however generous its `DEFAULT ''` is. |
| The gap marker was inserted but sorted to the bottom of the timeline | Positions incremented by 1, so there is no integer between the page just written and the cache below it — which is exactly where a gap marker has to go. Positions now advance by a stride of 1024. |

The last one is worth keeping in mind beyond this codebase: an ordering column
that cannot express "between" cannot express a gap, and the gap rule is
[04 §3](04-data-model.md)'s whole point.

A fifth, from the macOS chrome, is the one worth carrying furthest: **the
window was never on screen at all**, and every check passed anyway.
`QQuickWindow::grabWindow()` renders offscreen, so it produces a perfectly good
screenshot of a window that is not visible — pixel assertions, theme checks and
the video gate all stayed green while the app showed nothing. Visibility has to
be asserted against the window server (`count of windows` through the
accessibility API), not against a framebuffer grab, and the screen tour now
does so before it trusts anything it reads.

The related trap: a hardcoded crop in the video gate reported the video broken
(error 49) when it had merely moved 32 px, because the content began running
under the title bar. A check that assumes where content is will eventually lie
about whether it is right; the gate now measures the letterbox bounds first.

The QML singleton failure is the instructive one, and it is this document's own
lesson in a new costume: **every binding silently became `undefined`, and nothing failed.**
A `NaN` row height renders as an empty list, not as an error. `qmllint` did not
catch it, the build was clean, and the app exited 0. Only looking at the pixels
did — which is why [§2](#2-testing) requires the screen tour to read them, and
why the `--screenshot` flag exists on the binary rather than depending on an OS
screen-capture permission that CI does not have either.

### Why the test job runs on three platforms

Because the bugs are not the same. `QString`'s behaviour is identical
everywhere, but SQLite's locking, the credential store's failure modes, the
file-path handling, the notification backends and — most of all — the
undefined-behaviour that MSVC and Clang optimise differently are not. Running
the suite in one place would be running two-thirds of it never.

## 7. Logging

- `QLoggingCategory` per library — `aloha.network`, `aloha.store`, `aloha.media`,
  … — with sub-categories per area. Configurable at runtime through
  `QT_LOGGING_RULES` and from Settings → About in debug builds.
- **Redaction in the formatter, not at the call site.** The network category's
  message handler strips `Authorization`, `client_secret`, `code`,
  `code_verifier` and `access_token` unconditionally, so a new call site cannot
  leak by forgetting. Handles, content and URLs carrying ids are elided to a
  hash by default.
- Nothing that contains a post's text is logged above debug, and debug output is
  not written to the log file in release builds.
- The log file is capped at 10 MB with one rotation, under
  `QStandardPaths::AppDataLocation/logs/`, and is what Settings → About offers
  to open alongside a pre-filled issue.
- A debug-only network inspector behind a five-click gesture in
  Settings → About, showing recent requests with redacted headers. `#ifdef
  QT_DEBUG`, absent from release.

## 8. Performance budgets

| Metric | Budget |
|---|---|
| Cold launch → first painted row (warm cache) | 400 ms |
| Timeline scroll frame time, p99 | 8 ms |
| Shorts frame time, p99 | 8 ms |
| Memory, timeline with 500 cached rows | < 400 MB RSS |
| Memory, idle in tray with no window | < 150 MB RSS |
| Idle CPU, window open, streaming, nothing arriving | < 0.5 % of one core |
| Idle CPU, minimised to tray | < 0.1 % |
| Startup binary + resources | < 60 MB, excluding Qt and libmpv |
| Disk, image cache | 1 GB default ceiling |

The two idle-CPU rows have no Apple counterpart and are the ones a desktop app
is most often bad at. A QML application with an animating element it forgot to
stop, or a timer running behind a hidden window, burns a laptop's battery for
hours and nobody notices until a review says so. They are measured in CI on
Linux with `perf stat` over a 60-second idle window, and treated as failures.

Budgets are asserted where testable and profiled where not. Regressions are
bugs.

## As built — translation (G108)

- `qt_add_translations` reads every string of the app and its libraries;
  `ninja update_translations` updates `app/i18n/alohasocial_de.ts` (the full
  German catalog) and `alohasocial_en.ts` (plural forms only,
  `PLURALS_TS_FILE`).
- Menu titles are marked with `QT_TRANSLATE_NOOP("ActionTable", …)` and
  translated where shown (`ActionTable::menuTitle`); menu names stay keys.
- German uses the Apple app's wording where the English matches (informal
  "du"; Beitrag, Teilen, Favorisieren). `tst_AlohaCatalog` checks menus,
  plurals and a context lupdate once lost (a class whose own method is
  called `translate`).
- Dates follow `QLocale()`: the system's conventions, as macOS itself shows
  them for a mixed language and region.

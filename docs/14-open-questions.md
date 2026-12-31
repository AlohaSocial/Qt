# 14 — Open questions and assumptions

Decisions deliberately deferred, assumptions made where the specification had to
choose, and things to check before building against them.

## 1. Decisions taken in the interview

Recorded because they shaped everything else and because a later reader will
want to know they were chosen rather than defaulted into.

| # | Decision | Alternative rejected |
|---|---|---|
| 1 | **Qt Quick / QML** for the UI | Qt Widgets, and a Widgets-shell/QML-content hybrid. Widgets would have given a free native menu bar and stronger accessibility, and cost the Shorts pager, the gesture-driven media viewer and GPU compositing. |
| 2 | **Platform-adaptive chrome, identical content** | One Aloha look everywhere, and fully native-first per platform. The first reads as a port on Windows and Linux; the third triples the UI specification. |
| 3 | **Server translation only; no local AI** | A bundled llama.cpp/ONNX runtime, and a pluggable remote provider. Reasoning in [10 §1](10-ai-features.md). |
| 4 | **libmpv** for playback | Qt Multimedia, FFmpeg directly, and a Qt-Multimedia-now-libmpv-later interface. Reasoning in [01 §1](01-architecture.md). |
| 5 | **Qt 6.10 LTS, LGPLv3, recent OS only** | Qt 6.8 LTS for wider distro coverage; latest non-LTS; a commercial licence. |
| 6 | **Desktop only, mobile-ready core** | Android as a named post-1.0 phase, or from 1.0. See §2. |
| 7 | **Qt plus a short justified dependency list** | Qt only (which would have forced Qt Multimedia), and a pragmatic curated set. |
| 8 | **WebSocket streaming primary, polling underneath** | Porting the polling engine unchanged; streaming only. |
| 9 | **Tray, native notifications, system media, sharing in/out** — all four | Any subset. |
| 10 | **Native packaging per platform**, with a notice about newer versions instead of the built-in updater planned first | Store-only updates; Flatpak-first; CI artifacts and decide later. |
| 11 | **Independent of Nextcloud Desktop, but reads its account list** | Fully independent; sharing infrastructure with it; a plugin/companion model. |

## 2. Deferred past 1.0

- **Android.** Qt targets it, the C++ core carries no desktop assumption, and no
  Nextcloud Social Android client exists — so this is the most valuable deferred
  item in the list. It needs a compact shell, a touch interaction layer, share
  intents, UnifiedPush and Play Store packaging. Nothing in this specification
  blocks it; [01 §3](01-architecture.md)'s library split is what keeps it cheap.
- **iOS.** Technically possible and commercially pointless: the Apple app exists
  and is better.
- **A macOS AppleScript dictionary.** The CLI covers the same ground
  ([09 §8](09-platforms-integrations.md)) and a scripting dictionary is a
  surface that has to be maintained forever.
- **Cross-account merged timeline and merged notifications.** Genuinely useful,
  genuinely hard: deduplication across servers, ordering across clock skew, and
  per-post account context on every action. Every row already carries
  `account_id`, so it is additive. Deferred on Apple too.
- **A second window layout** — a narrow "column" window, Tweetdeck-style, with
  several timelines side by side. The three-column split is the right default
  and this is the obvious next thing a desktop client grows.
- **Real Picture-in-Picture** on macOS, if libmpv ever gains a path to
  `AVPictureInPictureController` or if a second player backend appears.
- **Distro packages** — `.deb`, `.rpm`, AUR. Flatpak covers the need; these are
  for packagers who want them and the build supports a system-Qt configuration
  for that reason.
- **Translations beyond English.** The structure is complete
  ([12 §4](12-conventions-quality.md)); shipping one is a pull request.

## 3. To verify before building against it

Inherited from [Apple 14 §3](../../Apple/docs/14-open-questions.md), plus what
this platform adds.

| # | Question | Where it matters |
|---|---|---|
| 1 | **Does the Qt Quick scene graph composite over libmpv at full rate on all three platforms, including Wayland and on integrated GPUs?** The whole architecture rests on it. | [01 §8](01-architecture.md), [13 Phase 0](13-implementation-plan.md) |
| 2 | Does Nextcloud Social accept `http://127.0.0.1:PORT/…` as a registered `redirect_uri`? RFC 8252 §7.3 says an authorisation server must permit loopback redirects, but implementations that reject non-TLS redirects wholesale are common. If it refuses, desktop sign-in falls back to the custom scheme, which is fragile on Linux. | [03 §4](03-auth-and-accounts.md) |
| 3 | Does it accept a newline-separated `redirect_uris` list of six entries? The Apple app sends one. Splitting on newlines is implemented; a length or count limit is not documented. | [03 §4](03-auth-and-accounts.md) |
| 4 | Does `POST /api/v1/statuses` honour an `Idempotency-Key` header, or ignore it? If ignored, retry-on-timeout can double-post and the composer needs a different safety net. **Inherited unresolved from Apple.** | [07 §5](07-composer.md) |
| 5 | Does it accept `scheduled_at` on `POST /api/v1/statuses`? The read/update/delete routes exist and a cron runs them; the creation path is unconfirmed. **Inherited unresolved.** | [07 §5](07-composer.md) |
| 6 | Is `only_media`/`only_video`/`only_news` a **422** on a server that does not implement them, or silently ignored? The probe assumes 422 and gates on `software.name` elsewhere. **Inherited unresolved.** | [02 §3](02-server-api.md) |
| 7 | Does `Account.avatar` still return `""` on current `master`? The defensive decode stays regardless, but an upstream fix is worth having. **Inherited unresolved.** | [04 §2](04-data-model.md) |
| 8 | What does a Nextcloud Social instance behind a typical reverse-proxy configuration do with a WebSocket upgrade request, once it has a streaming API? The health probe exists because the answer is usually "refuses it", and that shapes the default sync mode. | [02 §3](02-server-api.md), [08 §2](08-notifications-sync.md) |
| 9 | Does libmpv's HLS handling follow a `Link`-less master playlist served from `/media/playlist/{nid}` with the segments proxied, including on a redirect? The Apple app knows `AVPlayer` does. | [06 §3](06-media-modes.md) |
| 10 | Which Linux notification daemons advertise `inline-reply`? GNOME does. The UI offers reply only where advertised, so the answer changes what most Linux users see. | [08 §5](08-notifications-sync.md) |
| 11 | **What checks an Ed25519 signature?** The Aloha Directory's lists are signed with it. Qt has no call for it, Security.framework has none (CryptoKit has, for Swift only), Windows CNG documents none, and nothing else the app links does either. Candidates: OpenSSL's `EVP_DigestVerify` (in the Flatpak's runtime, copied into the AppImage and the macOS app by the packaging scripts, one more DLL on Windows), libsodium (small, but one more library in all four packages), or a vendored implementation (no package changes, but cryptography to maintain here). `SignatureVerifier::system()` is the one place to fill in; until then the list stays off. | [03 §10](03-auth-and-accounts.md), [01 §1](01-architecture.md) |

## 4. Worth proposing upstream to Nextcloud Social

[Apple 14 §4](../../Apple/docs/14-open-questions.md)'s six, all of which this
client wants too, reordered by what a desktop client gains:

1. **The streaming API.** On Apple this was the *second*-largest ask, behind Web
   Push. Here it is comfortably the largest: it is the difference between this
   app's primary sync path and its fallback, and a desktop client is exactly the
   client that can hold a socket open and make it worth the server's while.
2. **An `only_short` timeline narrowing**, decided on the write like
   `only_video` and `only_news` are, from the stored media meta. It would turn
   Shorts mode from a heuristic into an exact feed, for every client.
3. **Fill `meta.original.{width,height,duration}` for every video attachment.**
   The Shorts classifier degrades to deferred reclassification without it, and
   every client that lays out media needs the aspect ratio to avoid layout
   shift.
4. **Make the root-rewrite rules part of the standard installation guidance**,
   or register the routes at the root from the app. Every third-party client is
   blocked on this, and the discovery dance in
   [03 §2](03-auth-and-accounts.md) exists only because of it.
5. **A non-empty `static_url` distinct from `url` for animated custom emoji**, so
   a Reduce Motion reader can be shown a still.
6. **Web Push.** Still the right thing for the Apple app and for a future
   Android one, and of no use to this one.

And one this client adds:

7. **Document whether `Idempotency-Key` is honoured**, either way. Question 4 in
   §3 has been open across two client specifications now, and a line in the API
   documentation would close it for everybody.

## 5. Things intentionally not specified

- Exact pixel values, spacing numbers and animation durations. Those are the
  implementer's, within the design system's scale.
- The application icon and marketing assets.
- The precise wording of user-facing strings, beyond the few quoted where the
  wording carries a decision — the privacy statement in
  [10 §5](10-ai-features.md), the `drop`/`filter` footnote, "Your server manages
  your name and picture", and the autoplay cost line.
- Which of the seven themes is the default. System.
- The exact metrics of the three chromes. [05 §2](05-core-ui.md) sets what may
  differ and what may not; the numbers are design work.

## 6. Assumptions made without being asked

| # | Assumption | Why | Cost of being wrong |
|---|---|---|---|
| 1 | Application id `com.nextcloud.AlohaSocial`, URL scheme `alohasocial://`, product name "Aloha Social". | Consistency with the Apple app, which uses `com.nextcloud.alohasocial`. The capitalised form is the conventional one for a Flatpak/AppStream id. | Cheap now, expensive after the first release: it is the Flatpak id, the AUMID and the macOS bundle id. |
| 2 | A separate repository from the Apple app, with the fixture corpus vendored or submoduled in. | No shared code, two toolchains, two CI matrices. | A shared monorepo would make the fixture corpus a directory rather than a copy, which is the one real benefit. Reversible. |
| 3 | The composer is always a separate window, including for replies. | Desktop convention, and it is what people leave open. | A setting could offer an in-window composer. Additive. |
| 4 | Multiple windows on all three platforms, not only macOS. | There is no reason Windows and Linux should not have what the Mac has. | None; it falls out of the `Route`-per-stack design. |
| 5 | One active account **per window**, rather than per app. | A desktop can show two accounts side by side, and refusing to would be perverse. | It complicates the "current account" notion in the tray and the CLI, both of which resolve to the last-focused window's account. |
| 6 | Lucide for icons. | ISC, comprehensive, closest to SF Symbols in weight. SF Symbols may not be used. | A different set is a swap of one directory and the icon-name constants. |
| 7 | No background service, ever. | [08 §6](08-notifications-sync.md). | A person who wants all-day notifications must use Start at login. Stated in the setting's description. |
| 8 | Crash reports are local-only, with no opt-in uploader. | [11 §3](11-safety-privacy-distribution.md). | Diagnosing a crash depends on people filing issues. Accepted. |
| 9 | English-only at 1.0, with the structure complete. | Same as the Apple app. | None. |
| 10 | The two idle-CPU performance budgets. | A QML app with a forgotten animation burns a laptop and nobody notices. They have no Apple counterpart because iOS suspends the process. | They are strict. If they prove unattainable they are raised in this document, not quietly ignored. |

## 7. Where this specification will most likely turn out to be wrong

Written now, so that the answer can be compared against the guess.

1. **The graphics stack.** [01 §8](01-architecture.md) forces OpenGL
   application-wide to host libmpv. If Qt 6.10's OpenGL backend proves
   unacceptable on macOS — where it is deprecated by Apple and unmaintained in
   practice — the fallback is a per-platform split: Metal for the scene graph
   and a separate native-layer video surface, which breaks QML-over-video
   compositing and would force the Shorts action rail and the media viewer's
   overlays to be redesigned. This is the single largest risk in the document
   and Phase 0 exists to retire it.

1a. **Resolved: vibrancy works, with video.** `NSVisualEffectView` material,
   content under the title bar, and OpenGL-backed libmpv coexist. What it took
   is recorded in [05 §2](05-core-ui.md); the short version is that three of
   the four required steps failed silently rather than with an error, and one
   of them hid the window entirely.

1b. **The OpenGL decision costs less than first thought.** An earlier
   revision recorded here that forcing the OpenGL RHI backend for libmpv
   ruled out `NSVisualEffectView` vibrancy. It does not: the transparent
   window composited to black only because the surface format had no alpha
   channel, which must be requested before any window exists. Vibrancy and
   OpenGL-backed libmpv coexist, verified with video rendering into a vibrant
   window. What the backend choice does still cost is the full-height sidebar
   under the title bar, which Qt's cached content rect blocks — see
   [05 §2](05-core-ui.md).

   The general lesson is the one [12 §6](12-conventions-quality.md) keeps
   relearning: "the platform cannot do this" is usually "I have not
   configured it", and the way to tell them apart is to build the smaller
   thing that would prove it.

2. **Accessibility.** Qt Accessibility is real and it is not AppKit. The Apple
   app gets VoiceOver, Dynamic Type and Full Keyboard Access largely from the
   framework; here every one of them is work, and the estimate in
   [13 Phase 8](13-implementation-plan.md) is a guess. The most likely failure
   is not that it is impossible but that it is three times the size assumed.

3. **The three chromes.** [05 §2](05-core-ui.md) asserts that a chrome may not
   change a layout, which is what bounds the cost. That rule will come under
   pressure the first time a Windows convention wants a control somewhere the
   Mac does not have one. Holding the rule is the plan; discovering it cannot
   hold would mean either one look everywhere or a much larger specification.

4. **Streaming as the primary path.** It is primary against Mastodon and
   theoretical against Nextcloud Social, which has no streaming API today. If
   the upstream proposal in §4 goes nowhere, most Nextcloud users run on the
   polling fallback indefinitely — which works, and is what the Apple app does,
   but means the sync model's headline feature is unavailable to the primary
   target audience. [08](08-notifications-sync.md) is written so that this is a
   disappointment rather than a defect.

5. **libmpv in the packages.** Settled by the app being GPL: the usual GPL
   builds may be shipped ([01 §1](01-architecture.md)). What remains is keeping
   them current: the Windows one is pinned in `fetch-libmpv.ps1`, and a security
   fix in FFmpeg needs a new pin and a new release.

## 8. Implementation status

**Phase 0 is retired.** The gate in [13 Phase 0](13-implementation-plan.md) —
QML compositing over hardware-decoded libmpv inside a Qt Quick scene — passes
on macOS with `videotoolbox-copy`, verified against a reference frame rather
than by eye. §7's first risk is therefore reduced, **but only on one
platform**: Windows and Linux, and any Wayland session, are still unproven, and
the OpenGL-backend decision in [01 §8](01-architecture.md) stands or falls
there.

Two findings amend the specification:

1. `loadfile` must not be issued before `mpv_render_context_create` succeeds.
   A file loaded first is played with no video output at all, silently.
2. `MPV_RENDER_PARAM_FLIP_Y` is **0** with `QQuickFramebufferObject`, not 1.

Also implemented since: the macOS chrome (native menu bar from a single action
table, source-list sidebar, system title bar), OAuth sign-in with PKCE over a
loopback redirect, Keychain credential storage through Security.framework,
the account repository, real image and avatar loading with blurhash
placeholders, and the thread view. 151 tests pass.

Also implemented since: the composer with character counting, visibility
clamping, idempotency and the three games; notifications with v2 grouping and
filter chips; and the mode framework with Photos, Video, Shorts and Audio —
server-side narrowing where the capability exists, bounded client-side
over-fetch where it does not.

Partially implemented beyond that: the model layer, the HTML parser, the
network layer with API-base discovery and capability detection, the SQLite
store with the gap rule, and a three-column shell that reads a live public
timeline. 130 tests pass. What is not built is listed in the phases above;
the composer, the five non-Home modes, streaming, the platform layer and all
packaging are untouched.

Originally recorded here as: nothing is implemented. This document set is the specification, written before
the code, in the same shape as the Apple app's so the two can be read side by
side and diffed.

The Apple set records nine completed phases and a §6 full of what running the
app taught that reading the code did not. That section will have a counterpart
here, and it will be the most useful part of this document, and it cannot be
written yet.

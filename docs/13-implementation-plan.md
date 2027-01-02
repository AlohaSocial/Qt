# 13 — Implementation plan

> **Status: not started.** Nothing below `libs/` exists yet. The Apple app's
> equivalent document records nine completed phases; this one records intent.

Phases are ordered so that each ends with something demonstrable and so that the
riskiest unknowns are resolved first. Each lists its work packages and the
acceptance criteria that decide whether it is done.

A phase is a reasonable unit of work to hand to an implementing agent in one go.
Work packages within a phase are mostly parallelisable.

**The ordering differs from the Apple app's in one important way**: the
rendering-and-video spike is Phase 0, not Phase 5. On Apple, `AVPlayer` in
SwiftUI was a known quantity and could wait. Here, libmpv inside a Qt Quick
scene graph is the single decision the whole architecture rests on
([01 §8](01-architecture.md)), and discovering in Phase 5 that it does not work
would invalidate Phases 1 through 4.

---

## Phase 0 — Foundation and the graphics spike

**Goal:** the project builds on all three platforms with the right settings, and
the libmpv-in-Qt-Quick question is answered before anything is built on top of
it.

**Work packages**

- P0.1 CMake tree, presets for the three platforms in Debug and Release, Ninja,
  C++20, the warning set from [12 §1](12-conventions-quality.md) as errors, the
  nine library targets with the [01 §3](01-architecture.md) dependency graph
  enforced by a link-order test.
- P0.2 Dependency acquisition: Qt 6.10 via `aqtinstall`, libmpv per platform
  (Flatpak manifest on Linux, vendored LGPL build on Windows, Homebrew or
  vendored on macOS), QtKeychain, QCoro. A `FindMpv.cmake` that fails loudly
  with what to install.
- P0.3 **The spike.** A window that renders a Qt Quick scene with an
  `MpvPlayer` `QQuickRhiItem` playing an HLS stream, with QML overlaid on top of
  the video and animating. Built and run on macOS, Windows and Linux (X11 and
  Wayland), on integrated and discrete GPUs.
- P0.4 `AlohaDesign`: colour roles in four appearances, the type scale, spacing,
  radii, the icon provider over the vendored Lucide set, the theme model and its
  seven built-in themes, and the `Chrome` singleton with its three
  configurations.
- P0.5 `AlohaPlatform` skeleton: every interface from
  [01 §7](01-architecture.md) declared, with a null implementation and one real
  implementation each for notifications and the tray, on all three platforms.
- P0.6 CI: the nine jobs from [12 §6](12-conventions-quality.md), with the build
  and lint jobs live and the rest scaffolded.
- P0.7 `LICENSE`, SPDX headers, `CONTRIBUTING.md`, `CODE_OF_CONDUCT.md`,
  `ACKNOWLEDGEMENTS.md`, and the licence CI gate including the libmpv GPL
  assertion.

**Acceptance**

- Release builds succeed on macOS, Windows and Linux with warnings as errors.
- **P0.3 plays video with QML composited over it, at 60 fps, on all three
  platforms including a Wayland session.** If it does not, this phase does not
  end — the fallback paths (`MPV_RENDER_API_TYPE_SW`, or a per-platform
  native-window embed with the overlay reworked) are evaluated and
  [01 §8](01-architecture.md) is rewritten before Phase 1 starts.
- The design-system contrast test passes for all colour roles.
- A clean clone builds with only a Qt installation present.

---

## Phase 1 — Talking to a server

**Goal:** sign in to a Nextcloud Social instance **with and without** the root
rewrite, and to mastodon.social, from the same build, on all three platforms.

**Work packages**

- P1.1 `AlohaModels`: every wire type, the lossy decoding rules, the id and date
  readers, the unknown-enum handling, `ContentClassifier`.
- P1.2 `AlohaNetwork`: `ApiClient` on its own thread, `Endpoint`, `Paginated`,
  the `Link` parser, `ApiError`, `RateLimiter`.
- P1.3 `ServerProbe`: API base discovery (all six candidates, concurrent,
  lowest-numbered wins), the cross-origin-redirect refusal, nodeinfo
  cross-check, the re-probe trigger.
- P1.4 OAuth: app registration with the multi-URI redirect list, PKCE, the
  loopback `QTcpServer` with port fallback, the system-browser launch, token
  exchange, revocation, `.well-known/oauth-authorization-server` discovery, and
  the custom-scheme fallback path.
- P1.5 Credential storage through QtKeychain on all three platforms, including
  the Linux no-provider path and its session-only fallback.
- P1.6 `ServerCapabilities` detection, the streaming health probe, persistence,
  and the 24-hour refresh.
- P1.7 The mock server and its **eight** configurations, plus the fixture corpus
  copied from the Apple repository.
- P1.8 The sign-in window with its three states, the failure UI with the
  copyable web-server snippet, and the Nextcloud Desktop account lookup.

**Acceptance**

- Sign-in succeeds against the mock server in all eight configurations.
- Sign-in succeeds against a real Nextcloud Social instance **without** the
  rewrite rules applied — verified manually on each platform and recorded in the
  PR.
- Sign-in succeeds against mastodon.social.
- The loopback redirect works on macOS, Windows and Linux, including with a
  firewall prompt, and the custom-scheme fallback works when all five ports are
  taken.
- Decoding tests pass against the shared corpus, on all three platforms.
- No token, code or verifier appears in any log at any level.

---

## Phase 2 — Reading

**Goal:** a usable read-only client.

**Work packages**

- P2.1 `AlohaHTML`: the parser, link classification, custom emoji resolution
  through the image provider, the content-hash cache, off-thread parsing, and
  the StyledText contract with its rendering test.
- P2.2 `AlohaStore`: the SQLite schema, the connection pool, repositories, the
  change-signal mechanism, migrations including the destructive path and the
  corrupt-file path.
- P2.3 The timeline model: paging, gap markers, gap closing, position stability,
  delta application, cache-first paint, the "N new posts" pill.
- P2.4 `AlohaMedia`'s image half: the two-tier cache, downsampling at decode,
  the blurhash decoder, the DPR-aware cache key.
- P2.5 The status row and all its states: boost context, reply context, CW,
  sensitive media per policy, poll, card, action row, context menu, hover
  behaviour.
- P2.6 Thread view with ancestors, descendants, the indentation cap, edit
  history.
- P2.7 Profile view with all tabs and the relationship display.
- P2.8 The shell: the three-column split, the three chromes, the typed `Route`,
  `RouteResolver`, multi-window, state restoration.
- P2.9 Multi-account: the account list, per-window active account, switching,
  per-account caches.
- P2.10 Empty, error, offline and disconnected states for every list.

**Acceptance**

- Home, local and federated timelines read, page and refresh correctly against
  every mock configuration.
- A gap is inserted, rendered and closed correctly — verified by test.
- Scroll position never moves when new content arrives.
- Frame time p99 under 8 ms with 500 cached rows, on all three platforms.
- Cold launch to first painted row under 400 ms with a warm cache.
- Every screen navigable by keyboard alone and labelled for the platform's
  screen reader.
- The three chromes differ only as [05 §2](05-core-ui.md) permits — reviewed
  against the screenshot artefact.

---

## Phase 3 — Writing

**Goal:** post, reply, and interact.

**Work packages**

- P3.1 The composer window: text entry with incremental highlighting,
  autocomplete for `@`/`#`/`:`, character counting against the server's real
  limits, visibility, language, CW, the three games.
- P3.2 Media attachment: the file dialog, drag-and-drop, paste, pre-flight
  against the two size ceilings and the MIME list, transcoding, upload with
  progress, resumable-across-restart state, alt text editing.
- P3.3 The eight image adjustments: the shader, the CPU path, and the test that
  they agree.
- P3.4 The short-post card: the QML item, `grabToImage`, the three-way delivery
  of the words, and the stop-the-post-on-failure rule.
- P3.5 Polls, threads with the mid-thread failure path, drafts with autosave,
  scheduled posts.
- P3.6 `Idempotency-Key` handling and the offline send queue.
- P3.7 Actions: favorite, boost, bookmark, pin, mute conversation, delete,
  edit via `/source`, delete-and-redraft — all optimistic with reconciliation.
- P3.8 Relationship actions: follow, unfollow, bell, hide boosts, block, mute,
  domain block, note, add to list.
- P3.9 Attach from Nextcloud Files, and Login Flow v2.

**Acceptance**

- A post with 4 images and alt text, a poll, a CW and a non-default visibility
  posts correctly to both server kinds.
- A thread of 5 posts chains correctly; a simulated failure at post 3 leaves
  exactly 2 posted and resumes at 3 without duplicating.
- A retried post with the same idempotency key does not double-post.
- An upload interrupted by quitting the app resumes on next launch.
- Offline posting queues and drains on the reachability signal.
- The card renders identically to its preview, asserted by pixel comparison.

---

## Phase 4 — Live updates and notifications

**Goal:** the app tells you when something happened, and does it live where it
can.

**Work packages**

- P4.1 `StreamingClient`: connect, heartbeat, the event set, coalescing, backoff,
  the five-failure fallback, and **the reconnect-is-a-gap rule**.
- P4.2 `SyncEngine` and the poll scheduler with the interval table, backoff, the
  per-host token bucket, battery and focus handling, and wake-from-sleep.
- P4.3 Notifications screen: v2 grouped with v1 fallback, filter chips, unread
  counts, markers.
- P4.4 Notification policy screen and the requests inbox, with the
  `drop`-behaves-as-`filter` footnote.
- P4.5 Desktop notifications on all three platforms: categories, avatars,
  grouping, dedup across restarts, quiet hours, actions and inline reply where
  the platform has them, and the do-not-raise-for-what-is-on-screen rule.
- P4.6 Badges: dock, taskbar overlay, launcher entry, tray.
- P4.7 The tray popover, sharing the notifications model with the main window.

**Acceptance**

- Against a streaming mock, a new mention appears in the timeline within 250 ms
  and raises exactly one desktop notification.
- Against a Nextcloud Social mock (no streaming), the same mention appears
  within one poll interval, exactly once.
- Against a mock that advertises streaming and refuses the upgrade, the health
  probe catches it and the account runs on polling with the indicator shown.
- A socket dropped for 10 minutes and reconnected produces a gap marker, not a
  silent join — asserted by test.
- Markers never move backwards across two simulated clients.
- Notifications work on macOS (signed build), Windows (with the AUMID
  registered) and Linux (GNOME and KDE).
- Idle CPU with a socket open and nothing arriving is under 0.5 % of one core.

---

## Phase 5 — The modes

**Goal:** the product's differentiator.

**Work packages**

- P5.1 The mode framework: per-mode timeline keys, source selection, the
  capability-gated server filters, the client-side fallback with over-fetching
  and the last-page cursor rule.
- P5.2 Photos mode: grid and feed, the cell-size slider, collections with
  drag-and-drop, the Pixelfed Explore surface.
- P5.3 Video mode: cards, Continue Watching, the player with the three-step
  source ladder and mandatory fallback, the URL allowlist, watch-position
  reporting, comments, Detach player.
- P5.4 Shorts mode: the vertical pager, the player pool, preloading, the full
  pointer and keyboard interaction set, the action rail, the autoplay and
  battery policy, deferred reclassification.
- P5.5 The shared media viewer: zoom, drag-dismiss, paging, alt text, Save As,
  copy, keyboard control.
- P5.6 Audio mode with the docked mini-player and the three platforms' system
  media integration.
- P5.7 News mode (Nextcloud only).
- P5.8 24-hour shorts: the carousel, the player, seen reporting, posting, expiry.

**Acceptance**

- Each mode sources correctly on a server with the filters and on one without,
  with no duplicated or skipped rows across pages.
- A video with `hls_url` plays the ladder; a 404 on the master playlist falls
  back to `url` without the person noticing.
- **A federated PeerTube video plays through `/media/playlist/{nid}` and opens
  no socket to the origin host** — asserted by a network monitor in test.
- Watch positions round-trip; Continue Watching excludes the under-10 s and
  over-95 % cases.
- Shorts sustains the display refresh rate with a 3-item preload and at most 3
  live players, on all three platforms.
- **Every pointer-only action in Shorts has a keyboard equivalent.**
- Media keys control Audio mode on all three platforms.

---

## Phase 6 — Search, discovery and organisation

**Work packages**

- P6.1 Search with the three result sections and URL/handle resolution.
- P6.2 Explore: trends with the single-bucket history caveat honoured,
  suggestions, the directory, other servers' directories.
- P6.3 The follow constellation, with its determinism and its 24-star cap.
- P6.4 Lists: CRUD, membership, per-list timelines including the media modes.
- P6.5 Followed hashtags, hashtag timelines, local tag groups.
- P6.6 Bookmarks, favorites, conversations and direct messages with the
  mutual-follows opener.
- P6.7 v2 filters: management UI and client-side application.
- P6.8 Translation ([10](10-ai-features.md)) — small enough to live here rather
  than in a phase of its own.

**Acceptance**

- A pasted remote post URL opens in-app with working action buttons.
- A filter created in-app hides matching cached content immediately and stops
  hiding when it expires, without a refetch.
- Trends render without drawing a sparkline from a single data point.
- The constellation lays out identically twice for the same graph.

---

## Phase 7 — Desktop surfaces

**Work packages**

- P7.1 The menu bar on all three platforms, generated from the shortcut table,
  with macOS's standard roles set explicitly.
- P7.2 The three chromes, finished: title bars, materials, control metrics,
  sidebar treatments, scrollbars, focus rings.
- P7.3 Tray, close-to-tray, autostart, the popover, and the platform detection
  that hides them where they do not exist.
- P7.4 File-handler registration, drag-and-drop onto the icon, the clipboard
  paths, the global hotkey with its Wayland caveat.
- P7.5 The CLI, the D-Bus interface, single-instance forwarding, and
  `RouteResolver` handling every entry point.
- P7.6 URL scheme registration and fediverse-link resolution.
- P7.7 Taskbar and dock progress during uploads.
- P7.8 Settings, complete, including the Desktop and Updates sections and their
  hidden states.

**Acceptance**

- Every platform builds, launches, and performs its stated role.
- "Open with → Aloha Social" on an image opens a composer with it attached, on
  all three.
- A second launch with `--compose` reaches the running instance.
- The global hotkey works on macOS, Windows and X11, and reports its absence
  honestly on Wayland.
- Closing the last window behaves per platform convention and says so once.

---

## Phase 8 — Accessibility, localisation and polish

**Work packages**

- P8.1 Full accessibility pass on every screen with VoiceOver, Narrator, NVDA
  and Orca. Not the automated gate — a person driving the app with each.
- P8.2 Text-scale pass at 2.0× on every screen, fixing every truncation.
- P8.3 Keyboard-only pass on every screen.
- P8.4 Full localisation: every string in a catalog with a translator comment,
  pseudolocalisation clean, RTL verified.
- P8.5 High-DPI and mixed-DPI pass, including a window dragged between displays.
- P8.6 Performance pass against every budget in
  [12 §8](12-conventions-quality.md), including the two idle-CPU budgets.
- P8.7 Theme pass: all seven themes on all three platforms, with the pixel
  assertions from [12 §2](12-conventions-quality.md) in place.

**Acceptance**

- Every budget met on every platform.
- Every screen usable at 2.0× text scale.
- Every screen operable by keyboard alone and announced correctly by each
  platform's screen reader.
- No colour literal outside `AlohaDesign`.

---

## Phase 9 — Ship

**Work packages**

- P9.1 Onboarding: the "what is the fediverse" explainer, the first-account
  flow, the Nextcloud Desktop server list, mode selection.
- P9.2 Safety: the report flow with instance rules, block/mute/domain-block
  management, the account-removal path, the moderator screens.
- P9.3 Packaging: Windows installer and zip, Flatpak, AppImage, and the macOS
  DMG as a CI artifact. *Built by `release.yml`; Flathub is open. Official
  macOS downloads are provided by the native Apple app.*
- P9.4 Signing infrastructure: certificates in CI. *The workflow signs once the
  secrets exist; none does yet.*
- P9.5 The notice that a newer version exists, compiled out where something else
  updates the app. *Done.*
- P9.6 The GPL and LGPL obligations: dynamic linking, licence texts, where the
  sources are. *Done, see [11 §7](11-safety-privacy-distribution.md).*
- P9.7 Website, release notes, screenshots for Windows and Linux, AppStream
  metadata, Flathub submission.
- P9.8 Repository readiness: README, CONTRIBUTING, and a clean-clone build
  verified on a second machine per platform.

**Acceptance**

- Every artifact installs and runs on a clean machine of its platform.
- The Windows build passes SmartScreen; the Flatpak passes Flathub's review.
- Each package names the source of every library it carries.
- A clean clone builds and runs with only a Qt installation.

---

## Ordering notes

- **Phase 0's spike is the gate.** Everything in this specification assumes
  libmpv composites inside a Qt Quick scene at full rate on three platforms. It
  is the assumption most likely to be wrong and the most expensive to discover
  late. It must not be compressed, and it must not be declared done on one
  platform.

- **Phase 1 is the second-riskiest and must not be compressed either.** The
  no-rewrite discovery path is the difference between the app working for
  self-hosters and not, and it cannot be retrofitted. The loopback OAuth flow is
  new relative to the Apple app and touches firewalls, ports and three
  browsers.

- **Phase 4's streaming path is new work with no Apple counterpart to copy.**
  The reconnect-is-a-gap rule is where it will go wrong, and the test for it is
  written before the code.

- **Phases 5 and 7 are large and parallelisable**; each work package within them
  is independently testable.

- **Phase 8 is not optional and is not "polish" despite its title.** On Apple,
  Dynamic Type and VoiceOver come largely for free from the framework. Here
  almost none of it does, and a pass deferred is a pass not done.

- Nothing can slip past 1.0 except Phase 6's constellation and Phase 7's D-Bus
  interface, both of which are additive and neither of which anything depends
  on.

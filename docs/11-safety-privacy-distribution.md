# 11 — Safety, privacy and distribution

> Mirrors [Apple 11 — Safety, privacy and App Store requirements](../../Apple/docs/11-safety-privacy-appstore.md).
> The safety half is unchanged: it is a product obligation, not an App Store
> one, and it would be built the same way with no store in sight. The store half
> is replaced by three platforms' signing, packaging and update stories.

## 1. User-generated content requirements

The app shows content from arbitrary federated servers. Apple's App Review
Guideline 1.2 names four things a client must therefore have; all four are
built here, for the same reasons, and none of them is contingent on a review
board asking.

### 1.1 Filtering objectionable material

- Server-side v2 filters, with full management and client-side application over
  cached content ([04 §6](04-data-model.md), [05 §10](05-core-ui.md)).
- The sensitive-media reading policy, honoured identically in every mode
  ([06 §9](06-media-modes.md)).
- Content warnings collapse body and media, both.
- Domain blocks.

### 1.2 Reporting

Reachable from every status, every profile, and the media viewer.
`POST /api/v1/reports` with the status ids, an optional comment, the instance's
own rule ids where `/api/v1/instance/rules` returns any, and `forward` for a
remote account — offered, explained in one line, and off by default, because
forwarding a report tells another server who complained.

A report confirms in place and offers to block or mute the account in the same
step, which is what a person usually wants next and otherwise has to go and find.

### 1.3 Blocking abusive users

Block, mute (with duration and "also mute notifications"), and block-domain,
from the status context menu, the profile, and the report flow. A managed list
of each under Settings → Privacy & Safety, with unblock and unmute in place.

Blocking takes effect over cached content immediately, without a refetch.

### 1.4 A way to contact the developer

Settings → About → Report an Issue, opening the repository's issue tracker, and
a support address in the AppStream metadata, the macOS `Info.plist` and the
Windows installer's publisher information. Reachable without an account.

### 1.5 Terms of use

The instance's own terms and privacy policy from
`/api/v1/instance/terms_of_service` and `/api/v1/instance/privacy_policy`, shown
during sign-in where the server publishes them and from Settings → About
thereafter. Both 404 where the administrator has published none, and the row is
then hidden, not shown broken.

The app's own licence and the licences of Qt, libmpv, QtKeychain, QCoro, Lucide,
Inter and Source Serif are in Settings → About → Licences, generated at build
time from the dependency manifest so the list cannot drift from what shipped.

## 2. Account deletion path

Unchanged from [Apple 11 §2](../../Apple/docs/11-safety-privacy-appstore.md).

The app cannot delete a fediverse account: Nextcloud Social's account is a
Nextcloud account, and Mastodon's deletion flow is the server's. What it does:

- **Sign out** revokes the token, then deletes every local trace of the account
  — credential-store entries, database rows, cached media, drafts — and says so
  before doing it.
- **Delete your account** under Settings → Accounts links to the server's own
  account settings page, with one line explaining that the account lives on the
  server and only the server can remove it.
- Removing the last account returns the app to the sign-in screen with nothing
  retained.

## 3. Privacy

### What is collected

**Nothing.** There is no analytics SDK, no telemetry, no crash reporter that
phones home, no unique install identifier, no first-run ping, and no update
check that carries anything beyond what an HTTP request unavoidably carries.

This is verifiable and is verified: the `licence` CI job
([12 §6](12-conventions-quality.md)) asserts that the binary links nothing on a
denylist of analytics and crash-reporting libraries, and that no source file
contains a URL outside the account's own instance, the update manifest host, and
the repository.

### Crash reports

Local only. A crash writes a minidump next to the log, and Settings → About
offers to open the folder and a pre-filled issue. **Nothing is uploaded, ever,
including with consent** — an opt-in uploader is still an uploader to maintain,
a server to run and a promise to keep, and the repository's issue tracker does
the job.

### Network behaviour

- TLS at Qt's defaults, with no exception mechanism. An instance without a valid
  certificate cannot be added, and the sign-in screen says so plainly. There is
  no "trust anyway" affordance; adding one requires amending this section.
- Media loads from the instance's own host, and for federated video from the
  instance's proxy routes — **never from the origin**. This is why reading a
  post does not announce the reader to a server they never chose to talk to, and
  it is enforced by an mpv URL allowlist and asserted by test
  ([06 §3](06-media-modes.md)).
- Remote avatars and header images **are** loaded from their origin hosts,
  because Mastodon servers cache them and Nextcloud Social serves cached copies
  via `/document/get`. The local cache URL is preferred wherever the entity
  offers one.
- The update check contacts one host, stated in Settings → Updates, and can be
  turned off.
- The Nextcloud Desktop account lookup ([03 §9](03-auth-and-accounts.md)) reads
  one local file and contacts nothing.

### Camera, microphone and files

- Camera and microphone are requested only when the person starts a capture, and
  the platform's own prompt is what asks. macOS needs
  `NSCameraUsageDescription` and `NSMicrophoneUsageDescription` in the bundle;
  the strings are the Apple app's, adapted: "Aloha Social uses the camera when
  you record a video to post."
- File access is user-selected only: the system file dialog, drag-and-drop, and
  the paths the person types. The macOS build is sandboxed with
  `files.user-selected.read-write`; the Flatpak ships with **no** filesystem
  permission and uses the FileChooser portal.

### Credential storage, and its one honest failure

Tokens live in the OS credential store ([03 §5](03-auth-and-accounts.md)). On
Linux this can be genuinely unavailable — a headless session, a container, a
desktop with no Secret Service provider.

When it is, the app says so, once and plainly, and offers to hold the sign-in
**for this session only**, in memory, gone on quit. It does not silently write a
token to a file, and it does not refuse to run. A person who wants persistence
is told what to install.

### The data the app stores locally

The SQLite cache, the image cache, drafts, settings and the log. All under
`QStandardPaths` locations, all listed with their sizes in
Settings → Privacy & Safety → Data & Storage, all clearable there. The log is
capped at 10 MB with one rotation and never contains a token, a code, a verifier
or a post's content ([12 §7](12-conventions-quality.md)).

*As built* (Batch 4): the cache also keeps which notifications were raised as
desktop notifications (id, kind, time, group size — no content), dropped after
30 days and with the account. "Open at login" writes outside the app's own
locations only when turned on — a Login Item on macOS, a `Run` value on
Windows, `~/.config/autostart/com.nextcloud.AlohaSocial.desktop` on Linux —
and removes it when turned off. Signing out does not turn it off.

## 4. Content rating and what the stores need

The app shows content from servers it does not control, and every listing says
so in those words.

| Channel | Rating / declaration |
|---|---|
| Microsoft Store (if used) | 17+ / "Users Interact", "Unrestricted Internet Access" |
| Flathub | OARS `social-chat=intense`, `social-info=intense`, and `#not-for-kids` absent but the description explicit |
| macOS (direct) | No store, no rating; the website states it |

No channel is required. The primary distribution on every platform is the direct
download from the project's own releases, and the stores are conveniences.

## 5. Export compliance

Only standard TLS through Qt and the platform credential stores. No custom
cryptography beyond PKCE's SHA-256 over `QCryptographicHash`, which is a hash
and not encryption.

- macOS: `ITSAppUsesNonExemptEncryption = false` in `Info.plist`, claimed on the
  standard grounds — relevant only if the app is ever submitted to the Mac App
  Store, and recorded now so the answer is not invented later.
- No US export licence is required for a mass-market application using only
  standard TLS; this is stated in the release documentation rather than assumed.

## 6. Moderation

Unchanged from [Apple 11 §7](../../Apple/docs/11-safety-privacy-appstore.md).
A moderator surface over Mastodon's `/api/v1/admin/*`, which Nextcloud Social
serves from `AdminApiController`. The server's own `/moderation/*` routes need a
Nextcloud session **and** a CSRF token, which no API client has and none can
obtain — so without this a moderator can act from a browser and from nowhere
else.

- **Reports.** The unresolved queue and the handled one; one report shows who
  reported, who was reported, the posts, and the moderator's note. Take it, hand
  it back, resolve, reopen.
- **Accounts.** Filtered by origin and standing, searched by username. Silence,
  suspend, lift either, and stop forcing warnings on their media. A decision
  taken from a report resolves that report in the same call (`report_id`),
  because two calls could disagree.
- **Trends.** Hashtags, posts and links, with approve and reject. Rejecting
  hides; approving grants nothing — everything nobody has objected to trends
  already, which is the server's own arrangement, and the screen says so rather
  than implying a queue that does not exist.

Every route is gated on the caller being a **Nextcloud administrator**, checked
by the server on each one, whatever scope the token carries. A 403 hides the
whole section rather than showing empty lists to everybody else.

### Still deliberately excluded

- No local "AI content warning" or automated content classification — and here
  there is not even a model to do it with ([10](10-ai-features.md)).
- No client-side blocklist subscriptions.
- No instance configuration: storage, retention, relays, email and IP blocks,
  domain allow lists, setup checks ([00 §7](00-overview.md)).

## 7. Distribution

### Artifacts

| Platform | Primary | Secondary |
|---|---|---|
| macOS | Notarised universal `.app` in a signed DMG | Homebrew Cask |
| Windows | Signed MSIX | Signed NSIS installer, and a portable ZIP |
| Linux | Flatpak on Flathub | AppImage, and a source build for distro packagers |

Why two per platform: the primary is what most people should use and what the
website offers; the secondary exists because MSIX cannot be sideloaded on every
managed Windows machine, because a portable AppImage is what a person on an
unusual distribution actually needs, and because Homebrew is how a large share
of macOS developers install anything.

### Signing

- **macOS**: Developer ID Application certificate, hardened runtime, `--timestamp`,
  notarised and stapled. The signing identity lives only in CI secrets and a
  hardware key; no developer machine holds it.
- **Windows**: an EV or OV code-signing certificate on a hardware token or in an
  HSM, invoked through Azure Trusted Signing or `signtool` in CI. An unsigned
  Windows build triggers SmartScreen and is not shipped.
- **Linux**: Flatpak is signed by Flathub's own infrastructure; the AppImage
  ships with a detached GPG signature and a published key, and the release page
  gives SHA-256 sums for everything.
- **Reproducibility**: the build is not bit-reproducible and this document does
  not claim it is. What is guaranteed is that the release artifact is built by
  CI from a tagged commit, that the workflow is in the repository, and that the
  tag is signed.

### Updates

`AlohaPlatform::UpdateService`, per [01 §7](01-architecture.md):

- **macOS**: Sparkle 2 against an EdDSA-signed appcast. The public key is
  compiled into the binary; the private key lives in CI.
- **Windows**: WinSparkle against the same appcast format, with the same key
  arrangement.
- **Linux**: no in-app updater. Flatpak updates through Flathub; the AppImage
  checks the release feed and tells the person a new version exists without
  downloading it.
- **Disabled entirely** in a Flatpak, an MSIX (the Store updates it) and a
  Homebrew Cask (Homebrew updates it). The build carries a
  `ALOHA_UPDATE_CHANNEL=none` flag set by the packaging, and Settings → Updates
  is hidden rather than shown doing nothing.
- The check is a GET to one host, no identifiers, and can be turned off. What it
  sends is the version and the platform, and Settings → Updates says so.

### Repository requirements

Unchanged in spirit from [Apple 11 §6](../../Apple/docs/11-safety-privacy-appstore.md):

- the GPL-3.0-or-later `LICENSE` at the root, `// SPDX-License-Identifier: GPL-3.0-or-later` as the first line
  of every source file, asserted in CI.
- **No secrets in the repository**, and there are none to hold: OAuth clients
  are registered at runtime per instance via `POST /api/v1/apps`, so there is no
  app-wide client id or secret to leak. This is unusual and good, and the README
  says so.
- `CONTRIBUTING.md` covering the build requirements (Qt 6.10, CMake 3.28,
  a C++20 compiler), the dependency policy, and the test and accessibility bar.
- `CODE_OF_CONDUCT.md`.
- **A clean clone builds with no configuration beyond a Qt installation.** No
  API keys, no local `.cmake` the repository does not carry, no manual steps.
  Signing is the only thing CI has that a contributor does not, and an unsigned
  local build runs.
- `ACKNOWLEDGEMENTS.md` recording every bundled asset's licence: Lucide (ISC),
  Inter (OFL), Source Serif 4 (OFL), and the runtime dependencies' notices that
  LGPL requires.

### What LGPL requires of the distribution

Qt and libmpv are LGPL, so every artifact must:

1. **Link them dynamically.** No static Qt, no static libmpv, in any shipped
   build. Asserted in CI by inspecting the artifact's load commands, imports and
   `DT_NEEDED` entries.
2. **Ship the licence texts** and a notice naming the LGPL components and their
   versions, in `Settings → About → Licences` and in a `LICENSES/` directory
   inside each package.
3. **Allow relinking.** The release page publishes, for each artifact, the exact
   Qt and libmpv build configuration used, and a script that rebuilds the
   package against a user-supplied replacement library. This is the obligation
   people most often skip and it is not optional.
4. **Prefer the LGPL libmpv build** — `--enable-lgpl` against an LGPL FFmpeg.
   The app is GPL-3.0-or-later, so a GPL libmpv would be compatible; the LGPL
   build stays the default so the relinking promise above holds for it too
   ([01 §1](01-architecture.md)).

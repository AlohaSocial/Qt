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

The app's own licence and those of Qt, OpenSSL, libmpv and FFmpeg are in Settings →
About → Licences. The libraries are asked for their version and licence when
the page opens, so it is right for a GPL build and an LGPL one alike.

## 2. Account deletion path

As in the Apple app.

On Nextcloud Social the app deletes the Social account itself; on any other
server deletion is that server's own page. What it does:

- **Delete this Social account…** under Settings → Nextcloud (2026-12-22) asks
  the server to delete it: the whole handle has to be typed and one question
  answered, after an offer to take a copy. It takes the Nextcloud login. The
  Nextcloud account stays, except one that was made just for Social. When the
  server has said so, the app signs out of it as below.
- **Sign out** revokes the token, then deletes every local trace of the account
  — credential-store entries, database rows, cached media, drafts — and says so
  before doing it.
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
contains a URL outside the account's own instance, the update manifest host, the
Aloha Directory and the repository.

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
- Media loads from the address the instance gives, never from a post's
  `remote_url`. Nextcloud Social gives its own proxy routes, so reading a post
  there does not announce the reader to a server they never chose to talk to.
  Another server may point to another host, and the app follows it. The player
  opens `http` and `https` only, for playlists too ([06 §3](06-media-modes.md)).
- Remote avatars and header images **are** loaded from their origin hosts,
  because Mastodon servers cache them and Nextcloud Social serves cached copies
  via `/document/get`. The local cache URL is preferred wherever the entity
  offers one.
- The update check contacts one host, api.github.com, stated in Settings →
  About, and can be turned off. Only the packages for direct download have it.
- "Find a server with free accounts" asks directory.aloha.social for its list
  ([03 §10](03-auth-and-accounts.md)), when that page is opened and at no other
  time. The request carries the app's name and version, and nothing about the
  person. A server is asked for its own details when somebody looks at it.
- The Nextcloud Desktop account lookup ([03 §9](03-auth-and-accounts.md)) reads
  one local file and contacts nothing.

### Camera, microphone and files

- Camera and microphone are requested only when the person starts a capture, and
  the platform's own prompt is what asks. macOS needs
  `NSCameraUsageDescription` and `NSMicrophoneUsageDescription` in the bundle;
  the strings are the Apple app's, adapted: "Aloha Social uses the camera when
  you record a video to post."
- File access is user-selected only: the system file dialog, drag-and-drop, and
  the paths the person types. The macOS build runs in the hardened runtime but
  not in the App Sandbox; the Flatpak ships with **no** filesystem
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

Only standard TLS through Qt and the platform credential stores. Beyond that the
app hashes (PKCE's SHA-256 over `QCryptographicHash`) and checks signatures
(Ed25519 with OpenSSL, for the Aloha Directory's lists). Neither encrypts
anything, and neither is written here. The packages carry OpenSSL's libcrypto,
which can encrypt; the app does not ask it to.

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
| macOS | A disk image for Apple Silicon, macOS 15 or later | — |
| Windows (x86_64 and arm64) | An installer (Inno Setup), for one person by default | A portable zip |
| Linux (x86_64 and aarch64) | A Flatpak bundle | An AppImage, and a source build for distribution packagers |

`.github/workflows/release.yml` builds them by hand, on a pull request that
touches them, and on a tag `v1.2.3`. A tag also makes a **draft** release with
all of them and `SHA256SUMS`; a person tries it and publishes it. Nothing
publishes by itself. Flathub and a Homebrew Cask are not set up. Microsoft Store packages are
prepared separately as described below; the Store listing still requires
manual acceptance.

The scripts are in `app/packaging/`, and each fails rather than ship a package
that needs something from the machine it was built on. macOS 15 is the floor
because Homebrew's libmpv is built for the runner's system. There is no package for
Intel Macs: Homebrew no longer supports them, so there is no libmpv to ship.

### Microsoft Store (manual submission)

The separate `.github/workflows/store-windows.yml` workflow builds the native
x64 and ARM64 Qt app with the GitHub update check **disabled**, packages both
with the Windows SDK MakeAppx tool and produces a validated, unsigned
`AlohaSocial-<version>.0.msixbundle` under the `microsoft-store-bundle`
workflow artifact. The existing zip, installer, release draft and its signing
remain separate. No Store credentials, signing certificates or upload API are
used by this workflow. The fourth version component is 0 for Store use.

Partner Center has assigned the package name `AlohaSocial.AlohaSocial`,
publisher `CN=4CD82F92-1419-4A18-A236-A2052AAB5AFB` and publisher display
name `Aloha Social`; its package family is
`AlohaSocial.AlohaSocial_prdjeeytabjvg`. Store ID `9N10XTQZTGKT`:
https://apps.microsoft.com/detail/9N10XTQZTGKT (not a claim that the listing is
published).

1. Build from the reviewed stable tag (or run the Store workflow for local
   review), wait for both architecture packages and the bundle to pass.
2. Download the bundle artifact and extract the `.msixbundle`. For local
   installation testing, use a separately trusted **development** certificate
   whose subject exactly matches the package publisher; do not distribute
   these test-signed files. Keep the unsigned artifact for Partner Center.
3. On real x64 and ARM64 Windows devices, test sign-in, timelines, video/audio,
   URL activation, notifications, Windows App Certification Kit and uninstall/
   upgrade. A packaged app uses the registered AUMID for toasts, not the
   unpackaged shortcut ID. Open-at-login is intentionally unavailable for
   MSIX until an actual StartupTask integration is implemented.
4. Fill the existing Partner Center product's listing, privacy policy,
   accessibility, age/content rating and review notes (including the reason
   for the desktop full-trust capability and a test account if reviewers need
   one). Upload the **unsigned** bundle to the Packages step, then review and
   submit manually. Microsoft signs accepted Store packages; Store signing
   requires no direct-download certificate. Passing MakeAppx validation is
   not Store certification. Inspect the full third-party license/source
   notices and installer behavior before submission.

Official Microsoft guidance: [package requirements](https://learn.microsoft.com/en-us/windows/apps/publish/publish-your-app/app-package-requirements),
[Microsoft Store readiness checklist](https://learn.microsoft.com/en-us/windows/apps/publish/store-readiness-checklist),
[MakeAppx](https://learn.microsoft.com/en-us/windows/msix/package/create-app-package-with-makeappx-tool).
The GPL/LGPL obligations remain the same for distribution via the Store;
confirm the listing and distribution terms preserve users' license rights and
the corresponding source and any required installation information are
available. No certificate, account or listing was created by these scripts.

### Signing

*As built:* a tag signs and notarises the disk image when the repository has
the secrets `MACOS_CERTIFICATE` (a .p12 in base64), `MACOS_CERTIFICATE_PASSWORD`,
`MACOS_SIGNING_IDENTITY`, `MACOS_NOTARY_KEY` (a .p8 in base64),
`MACOS_NOTARY_KEY_ID` and `MACOS_NOTARY_ISSUER`, and signs the Windows app and
installer with `WINDOWS_CERTIFICATE` (a .pfx in base64) and
`WINDOWS_CERTIFICATE_PASSWORD`. **None of them is set, so today's packages are
unsigned**: macOS and SmartScreen warn. What follows is the target.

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

The app does not update itself. The packages for direct download (disk image,
installer, zip, AppImage) look for a newer version and say so; the person
fetches it.

- `UpdateChecker` asks the GitHub releases API of this repository at most once
  a day. Drafts and pre-releases do not count.
- The request carries the app's name and version, and nothing about the person
  or the computer. A failure is silent and tried again the next day.
- A newer version is one toast and a line in Settings → About with a button
  that opens the releases page. Nothing is downloaded.
- A switch beside it turns the check off.
- It is compiled in only with `ALOHA_UPDATE_CHECK=ON`. The default is off, so
  the Flatpak, distributions' packages and a build of one's own contact nobody.

Sparkle and WinSparkle were planned here. They would put a signing key and an
appcast to look after behind every release; this can still be done later.

### Repository requirements

Unchanged in spirit from [Apple 11 §6](../../Apple/docs/11-safety-privacy-appstore.md):

- the GPL-3.0-or-later `LICENSE` at the root, `// SPDX-License-Identifier: GPL-3.0-or-later` as the first line
  of every source file, asserted in CI.
- **No secrets in the repository**, and there are none to hold: OAuth clients
  are registered at runtime per instance via `POST /api/v1/apps`, so there is no
  app-wide client id or secret to leak. This is unusual and good, and the README
  says so.
- `CONTRIBUTING.md` covering the build requirements, the dependency policy, and
  the test and accessibility bar.
- `CODE_OF_CONDUCT.md` — not written yet.
- **A clean clone builds with no configuration beyond a Qt installation.** No
  API keys, no local `.cmake` the repository does not carry, no manual steps.
  Signing is the only thing CI has that a contributor does not, and an unsigned
  local build runs.
- `ACKNOWLEDGEMENTS.md` with the runtime dependencies' licences. No font and no
  icon set is bundled.

### What the GPL and LGPL require of the distribution

Qt is LGPL. libmpv and FFmpeg are LGPL in the Flatpak and GPL in the other
packages ([01 §1](01-architecture.md)). OpenSSL is under the Apache licence, which
wants its text passed on; it is treated like the others. So every package:

1. **Links them dynamically**, as separate files somebody can replace.
2. **Carries the licence texts** in a `LICENSES/` or `Licences` directory, and
   the notice in Settings → About.
3. **Says where the source is.** `THIRD-PARTY-SOURCES.txt` names the exact
   version of each library and where its source and build recipe are. It is
   written from the libraries that were actually copied, except on Windows,
   where libmpv and OpenSSL are one pinned file each. The app's own build recipe
   is this repository at the tag, so a package can be built again with another
   Qt, libmpv or OpenSSL.

A link to somebody else's server is only as good as that server. Keeping a copy
of the sources beside each release would be safer and is not done.

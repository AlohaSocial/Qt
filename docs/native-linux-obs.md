<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
# Native Linux distribution through Open Build Service

The project-owned OBS target is [`home:aloha-social/aloha-social`][package]. This
is independent of the existing Flatpak, AppImage and Windows/macOS builds. This
document describes the release machinery; it does not claim that the package
has been published or that every target in OBS builds Aloha Social.

## Release source and verification

A release must correspond to a published, stable `vX.Y.Z` GitHub release. The
version in `CMakeLists.txt` and newest AppStream release must match its tag. The source stage uses the
tracked bytes from the exact Git commit, not the current contents of `main`
or an arbitrary mutable tarball. The Debian and RPM source archives are
byte-identical and are built locally with fixed gzip headers. Debian packaging
is kept in a separate `3.0 (quilt)` source archive. The Debian changelog and RPM
spec template are updated to the same source version, without changing the
application's version or inventing a maintainer identity.

Prerequisites for the source stage: Python 3.12+, Git, `dpkg-dev`, `xz-utils`,
and a Linux checkout containing the exact tag and its commit. Use a fresh
output directory:

```sh
TAG=v1.0.0  # example only; choose a release containing the native packaging
COMMIT=$(git rev-parse --verify "refs/tags/${TAG}^{commit}")
python3 app/packaging/obs/release.py prepare \
  --tag "$TAG" --commit "$COMMIT" --output native-sources
python3 app/packaging/obs/release.py sync --source native-sources \
  --tag "$TAG" --commit "$COMMIT"
```

The second command is a local **dry-run**. It verifies all checksums, rejects
unexpected files and ensures the generated `_service` verifies every source
file. It does not read credentials or make a network request. A stage prepared
without `--tag` is a CI-only snapshot and cannot be published; CI can use that
mode to test native packaging changes before a release exists:

```sh
python3 app/packaging/obs/release.py prepare \
  --commit "$(git rev-parse HEAD)" --output native-sources-ci
```

The output contains the RPM spec and `aloha-social-X.Y.Z.tar.gz`, the
Debian `.dsc`, `.orig.tar.gz` and `.debian.tar.xz`, a generated `_service`,
and `aloha-release.json`. The source service uses OBS's `verify_file` service
with SHA-256 rather than following any mutable branch or fetching during a
sandboxed build. The maintainer can extract the Debian source directly with
`dpkg-source -x path/to/aloha-social_X.Y.Z-1.dsc`. Repeated preparation from
the same commit with the same packaging toolchain should produce matching
hashes. The tests exercise that property; a build on another version of the
compression tools may not be byte-for-byte identical.

Local regression tests (no OBS account required):

```sh
python3 app/packaging/obs/test-release.py
```

## Native CI and release artifacts

`.github/workflows/native-linux.yml` builds the same verified source on the
native x86-64 and ARM64 GitHub runners, inside pinned official distribution
container manifests. The first container builds the package with the
distribution Qt, libmpv and OpenSSL and executes the upstream test suite. A
separate fresh container installs the binary with its declared runtime
dependencies, starts the real Qt application through Xvfb, reinstalls and
starts again, uninstalls, and verifies that the test profile survives.
These are install and same-version reinstall tests, not evidence of an
upgrade from an earlier native package or a full GNOME/Plasma hardware
acceptance test. The upstream tests use mock services to cover sign-in,
credential storage, media and notifications without real user accounts.

The candidate matrix is Debian 13, Ubuntu 26.04, Fedora 44, openSUSE
Tumbleweed and Leap 16.0, each on amd64 and arm64. Package index and OCI
manifest availability are not equivalent to a passing binary build; only
a successful named CI artifact with its `tested.json` and package checksum
establishes that this revision built and installed on a target. Old LTS
releases whose Qt or CMake versions are below the project's minimum use
the existing AppImage or Flatpak instead of an untracked SDK.

Pull requests and normal manual dispatches generate CI-only artifacts. The
source stage validates release tag/CMake/AppStream alignment, then ten native
package jobs must succeed before downstream publication is even eligible.
Each artifact includes the binary package, metadata and successful install
evidence. The release step independently verifies all evidence and checksums
and refuses to replace already uploaded GitHub release assets.

The fresh openSUSE installation accepts only the directly supplied local RPM
from its own build container after verifying the recorded SHA-256 digest.
The local-file exception does not disable signature verification for packages
from distribution repositories. GitHub release assets are checksum-verified,
not signed by the OBS project key. The separately published OBS repository
must use its actual project signing key and signed repository metadata; the
transient CI install is not evidence of production repository signing.

After reviewing the packaging and passing real distribution tests, authorized
maintainers may configure a protected GitHub environment `native-linux-release`
and set repository variable `NATIVE_LINUX_AUTO_RELEASE=true` to attach verified
native packages to future official stable GitHub releases. No extra write
permission is granted to PR/test jobs. Native release checksums are separate
from the existing AppImage/Flatpak/Windows/macOS release manifest.

For the additional OBS step create protected environment `native-linux-obs`,
set `NATIVE_LINUX_OBS_PUBLISH=true`, and supply the scoped `OBS_USERNAME` and
`OBS_PASSWORD` secrets and `NATIVE_LINUX_OBS_TARGETS` variable. The latter is
a JSON array of triples mapping a successfully tested CI target to the actual
OBS target and repository-path chain, for example (placeholders, not verified
repository names):

```json
[{"target":"debian13","architecture":"x86_64","repository":"ACTUAL_OBS_REPOSITORY","paths":[{"project":"ACTUAL_BASE_PROJECT","repository":"ACTUAL_BASE_REPOSITORY"}]}]
```

The allowed CI targets are `debian13`, `ubuntu2604`, `fedora44`, `tumbleweed`,
`leap16`. The release gate rejects any mapping without a matching successful
artifact. The OBS helper then verifies the authenticated repository metadata
against that mapping. Both publish variables default to disabled. The workflow
does not create the OBS project, enable publishing, register names or modify
GitHub releases unless the maintainer explicitly opts in through that protected
configuration.

For runtime acceptance before enabling automatic publication, also perform
a real GNOME and KDE Plasma test of OAuth and keyring persistence, tray and
notifications, local media playback (software and GPU), and updating from a
previous real native package once one exists. The CI smoke tests are not a
replacement for those acceptance checks.

## One-time maintainer configuration

1. Open the public OBS [package][package] and check that it belongs to the
   intended project. Sign in as an authorized maintainer. The synchronization
   helper will not create or edit an OBS project or package.
2. In the project's **Repositories** tab, add only distribution versions for
   which the native build and installation tests have passed, selecting the
   tested `x86_64` and/or `aarch64` architectures. OBS target names and dependencies
   evolve: inspect the actual project metadata, rather than copying repository
   names from an example. A maintainer can inspect it with
   `osc -A https://api.opensuse.org meta prj home:aloha-social`.
3. Confirm build and publishing flags deliberately. Keep publishing disabled
   while testing new distributions or architectures. Verify policy, dependencies,
   license notices, GPG project signing key and the OBS build/installation
   results before enabling publication for a target. Do not select additional
   architectures simply because OBS offers them.
4. Configure a dedicated OBS automation account with permission for this package
   only (or the narrowest available project permission), rather than a personal
   account with broad publishing rights. Store `OBS_USERNAME` and `OBS_PASSWORD`
   in a **protected GitHub Actions environment** for release publishing. The
   current OBS source commit workflow needs normal `osc` credentials; a
   runservice/webhook token grants service triggers, not arbitrary package
   source commits. Restrict the release environment to the official repository
   and approved releases, with required reviewer(s) if appropriate. Rotate the
   credentials if compromised. Never paste them in scripts, PRs or logs.
5. Supply CI with the whitelist of the **actual OBS repository names and their
   tested architectures**. The protected publish job must produce a JSON list
   only from successful matching native build **and installation** jobs. For
   example, the following is an illustrative schema, not a verified target name:

   ```json
   [
     {"repository": "ACTUAL_TESTED_OBS_REPOSITORY_NAME", "architecture": "x86_64",
      "paths": [{"project": "ACTUAL_BASE_PROJECT", "repository": "ACTUAL_BASE_REPOSITORY"}]}
   ]
   ```

   The helper compares the project's live repository/architecture and exact underlying repository path chain to the
   list and rejects unexpected targets, even ones that are currently disabled.
   No automated source upload should be enabled until this is configured. If a
   dependency is unavailable, keep that target out rather than silently bundling
   incompatible libraries, weakening tests or claiming support for it.

### Publishing a tested release

Only the approved release-publishing job should execute this explicitly
mutating command, **after** matching binary build, installation and smoke-test
jobs have succeeded. It must receive the previously validated native source
stage, the exact release checkout with the same packaging toolchain, the release commit and the matching list of successfully tested OBS
targets. It must not be used by untrusted pull request workflows.

```sh
python3 app/packaging/obs/release.py sync --source native-sources \
  --tag "$TAG" --commit "$COMMIT" \
  --tested-targets tested-obs-targets.json --publish
```

The helper reproduces the source stage from the exact release checkout (use
`--repo` if it is not the helper repository), rechecks the published upstream
GitHub release and authoritative tag commit, checks all source hashes, verifies
the configured OBS targets, and
uses a fresh isolated `osc` checkout to make one ordinary package-source
commit. Credentials are only placed in a temporary mode-0600 configuration
file removed when the helper exits; the password is not a command-line
argument and local OBS source services are not executed. The project and
package are fixed; the helper will not create a project, publish a GitHub
release, modify unrelated OBS configuration, replace unknown pre-existing
package files, downgrade an existing release or silently replace a version.
An identical existing stage is idempotent and needs no commit. A package that
already has files not managed by this helper requires a manual migration
review first.

A successful source commit means **OBS accepted the sources**, not that OBS
has built or published the packages. Inspect the package's live build results
and install the binaries on the matching distributions, before enabling
publication of a new target. For existing approved targets the configured OBS
publishing policy governs when successful builds become available. If OBS
rejects a service, fails a build, or changes a distribution's repository path,
inspect the actual output rather than retrying blindly. Maintain separate
staging targets if pre-publication testing of the OBS-built binaries is required.

## User installation after publishing

Once an approved target has succeeded and been published, the OBS package page
and corresponding [software search][search] provide the exact repository,
architecture and instructions. Do not document guessed distribution paths or
promise a direct install before the target's signed metadata is online. The
project can be checked read-only at [the published repository directory][repo].
For each target verify the distribution identity, the actual release key's
authenticated fingerprint, and signed repository metadata (`InRelease` or
`Release` plus `Release.gpg` for APT; `repodata/repomd.xml` plus its signature
for RPM). Never disable GPG verification to get an installation working.

For APT, add the verified OBS project key to a dedicated keyring under
`/etc/apt/keyrings/` and use the exact OBS repository in a source definition
with `Signed-By` (do not use global `apt-key`). Once the package page offers a
published **flat APT repository** for your exact distribution, copy its HTTPS
repository and key URLs and verify its signing key fingerprint against the
OBS project's authenticated maintainer information. The instructions below
are a template until those three values are confirmed; they deliberately do
not guess a distribution-specific URL or a key fingerprint.

```sh
# First set OBS_APT_URL, OBS_KEY_URL and OBS_KEY_FINGERPRINT from the verified
# published target (the fingerprint is uppercase hexadecimal, no spaces).
(
  set -eu
  : "${OBS_APT_URL:?set verified OBS APT repository URL}"
  : "${OBS_KEY_URL:?set verified OBS public key URL}"
  : "${OBS_KEY_FINGERPRINT:?set authenticated project key fingerprint}"
  case "$OBS_APT_URL" in https://download.opensuse.org/repositories/*) ;; *) exit 1 ;; esac
  case "$OBS_KEY_URL" in https://download.opensuse.org/repositories/*) ;; *) exit 1 ;; esac
  key=$(mktemp)
  trap 'rm -f "$key" "$key.gpg"' EXIT
  curl --proto '=https' --fail --silent --show-error --location "$OBS_KEY_URL" -o "$key"
  keyinfo=$(gpg --batch --with-colons --show-keys "$key")
  # Refuse a key file containing unrelated additional primary keys.
  test "$(printf '%s\n' "$keyinfo" | awk -F: '$1=="pub" {n++} END {print n+0}')" = 1
  actual=$(printf '%s\n' "$keyinfo" | awk -F: '$1=="fpr" {print $10; exit}')
  test "$actual" = "$OBS_KEY_FINGERPRINT"
  gpg --batch --dearmor -o "$key.gpg" "$key"
  sudo install -d -m 0755 /etc/apt/keyrings
  sudo install -m 0644 "$key.gpg" /etc/apt/keyrings/aloha-social.gpg
  printf 'deb [signed-by=/etc/apt/keyrings/aloha-social.gpg] %s/ ./\n' \
    "${OBS_APT_URL%/}" | sudo tee /etc/apt/sources.list.d/aloha-social.list >/dev/null
)
```

This syntax is appropriate for a flat APT repository; if the OBS package page
offers an archive with a different suite/component layout, use its exact
suite and component values with the same dedicated `signed-by` keyring.
After the repository has been added once:

```sh
sudo apt update
sudo apt install aloha-social
```

A downloaded, authenticated `.deb` matching the system can alternatively be
installed with `sudo apt install ./filename.deb`, but does not automatically
add the OBS repository. Once the source is configured, `sudo apt upgrade`
offers package updates in the normal way. On Fedora or openSUSE, add only the
verified target-specific OBS RPM repository using the native DNF/Zypper repo
management command appropriate to the installed distribution version, verify
the project signing key, then use:

```sh
sudo dnf install aloha-social    # Fedora
sudo zypper install aloha-social # openSUSE
```

The `.deb`/`.rpm` artifacts do not automatically add the repository, and the
native installer commands do not make Aloha Social part of Debian, Ubuntu,
Fedora or openSUSE's official default repositories. That requires separate
upstream distribution inclusion and review. For a direct-download fallback
use the existing trusted GitHub release artifacts for a matching architecture.

## Verification limits at the time this integration was added

The public project/package metadata endpoints currently require authentication
(HTTP 401 for anonymous reads on 2027-01-02), and the public download directory
returned HTTP 404. Therefore the exact enabled targets, repository metadata,
key and actual publication are unverified. No OBS configuration, source or
publishing change was made during development. Treat this as release-preparation
plumbing, not evidence of an available APT/RPM repository. Check the package
and project using an authorized account before enabling rollout.

Official references: [OBS source services][services], [OBS command line][osc],
[OBS publishing upstream binaries][upstream], [OBS authentication and tokens][auth],
[Debian signed repository guidance][apt].

[package]: https://build.opensuse.org/package/show/home:aloha-social/aloha-social
[repo]: https://download.opensuse.org/repositories/home:/aloha-social/
[search]: https://software.opensuse.org/
[services]: https://openbuildservice.org/help/manuals/obs-user-guide/cha-obs-source-services
[osc]: https://openbuildservice.org/help/manuals/obs-user-guide/cha-obs-osc
[upstream]: https://openbuildservice.org/help/manuals/obs-user-guide/cha-obs-best-practices-upstream
[auth]: https://openbuildservice.org/help/manuals/obs-user-guide/cha-obs-authorization-token
[apt]: https://www.debian.org/doc/manuals/debian-handbook/sect.package-authentication.en.html

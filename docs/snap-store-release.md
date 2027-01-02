<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
# Snap packaging and releases

Aloha Social Desktop can be packaged for the Linux Snap ecosystem, independently
of AppImage, Flatpak and the Windows package. The package uses the stable Ubuntu
26.04 base (`core26`), Qt 6 from that base, libmpv, and Canonical's GPU extension.
It builds natively on amd64 and arm64; no cross-compiled binary is relabelled as
a native build. Store publication is deliberately disabled by default.

For the upstream maintainer's activation procedure, see the
[automated Snap Store release runbook](snap-store-automation.md).

## Build and install locally

Use an appropriately sized Ubuntu machine of the target architecture with
hardware virtualization or LXD enabled. Follow the
[Snapcraft setup guide](https://documentation.ubuntu.com/snapcraft/stable/how-to/set-up-snapcraft/)
and install the stable Snapcraft version:

```sh
sudo snap install snapcraft --classic
snapcraft pack
sudo snap install --dangerous ./aloha-social_*.snap
snap run aloha-social
```

The `--dangerous` flag permits installing an unsigned local test artifact; it
does not disable strict confinement. Do not use `--devmode` or `--classic` for
runtime validation. For local builds, use the resulting filename rather than the
wildcard if more than one artifact is present. If the graphics content provider
does not install automatically, install `mesa-2604` and inspect
`snap connections aloha-social`. The Snap GPU extension handles GPU-library
selection; it does not guarantee acceleration on every hardware/driver pair.

Snapd refreshes Store-installed packages automatically; no in-app GitHub update
checker is built in. Configuration and persistent app data stay in the snap's
revision-specific user directory (snapd copies this during refresh); caches are
shared between revisions. The package does not automatically migrate existing
native or Flatpak settings.

## Confinement and desktop integration

- `network` permits server and Fediverse access; `network-bind` is needed for
  the loopback OAuth callback, not an externally exposed application server.
- `desktop`, `desktop-legacy`, `x11` and `wayland` permit native dialogs,
  notifications and tray integration on supported desktop environments.
- `opengl`, the GPU content provider and `audio-playback` support rendering
  and media playback; the MPRIS slot provides desktop media controls.
- `home` permits explicit local-media selection and export to supported
  non-hidden home files. Snap's filesystem policy still applies; arbitrary
  system locations and removable media are not granted.
- Qt uses its XDG Desktop Portal platform theme for supported file dialogs. A
  portal implementation on the host is required. The standard `icon-themes`
  content plug supports common system icons and cursors. The snap also includes
  Adwaita icon and cursor fallbacks, SVG Qt plugins and a relocated fontconfig
  configuration for systems without a connected theme provider. The user's
  selected cursor theme and size are not overwritten.
- The snap uses the [Secret portal](https://snapcraft.io/docs/how-to-guides/snap-development/use-the-secret-portal/),
  which the `desktop` interface grants access to, for a per-application key.
  The credential vault is encrypted and authenticated inside the snap. No
  broad `password-manager-service` plug is requested, and no existing host
  keyring entries are migrated. A compatible Secret portal backend on the
  host is required for persistence. If the portal is unavailable or denies
  access, the app holds credentials in memory for the current session only;
  an existing encrypted vault is not overwritten. Confirm actual persistence
  and denial behavior on installed snaps before enabling publication.
- Notifications use the scoped XDG Notification portal rather than the direct
  host notification daemon. No direct fallback is attempted if denied.
- Tray visibility and placement, notification delivery, and OAuth depend on
  host desktop services. See the acceptance checklist below; a passing start
  test is not a claim that these integrations work on every host.

## CI, artifacts and acceptance

The independent **Snap packages** workflow builds both amd64 and arm64 with
Snapcraft's isolated build environment and the same staged dependencies. Its
native smoke test checks the actual snap architecture and strict confinement,
installs the local unsigned snap, checks native theme-icon rendering and default
font selection with and without the shared icon provider, invokes the executable
and renders a real Qt login frame under Xvfb. Both package artifacts include SHA-256 checksums. The
login frame is a diagnostic output, not marketing material.

The following must be exercised on real installed snaps before enabling Store
publication:

| Check | Acceptance |
| --- | --- |
| Install / launch | Both architectures; ordinary strict install; GNOME and KDE |
| Wayland / X11 | Main window, dialogs and focus work; close and relaunch |
| OAuth | Open default browser, callback returns to correct account |
| Credential storage | Restart with supported Secret portal, then deny access and verify safe session-only behavior |
| Notifications and tray | Delivery, action click, correct monitor placement |
| Start at login | Enable and disable login autostart; verify the snap launcher opens once |
| Media | Play/seek audio and video; MPRIS and keyboard media controls; test acceleration on real GPU |
| Files | Select a local image/video and perform an explicit upload and export |
| Refresh | Install a newer signed revision, refresh, confirm account and configuration remain; test revert |
| Accessibility | Keyboard navigation, system scaling and dark/light themes |
| Offline / errors | Clear actionable error when unavailable; no secret logging |

For the Store listing, use the original icon from
`app/packaging/icons/com.nextcloud.AlohaSocial.svg`. Capture real 1920×1080
desktop screenshots of the installed snap (timeline, media, profile, messaging,
settings), using a clearly identified synthetic/demo account with no private
data. Do not use generated mockups or the Xvfb login screenshot as proof of
working features. Use the existing project description and link to
[project source](https://github.com/AlohaSocial/Desktop) and
[security and privacy information](11-safety-privacy-distribution.md). A
maintainer should select the accurate Store categories and confirm a proper
public privacy URL prior to submission.

## Initial Store setup (maintainer only)

The public [Aloha Social Snap Store listing](https://snapcraft.io/aloha-social)
currently offers an edge-channel preview. Install it with
`sudo snap install aloha-social --edge`. Do not advertise a stable channel until
an approved stable release is available. Maintainers should use the existing
publisher account and follow the Store's
[registration guide](https://snapcraft.io/docs/register-a-snap) for new packages.

Do not put passwords, API tokens or exported credentials into the repository.
After registration, a maintainer can export limited Snapcraft Store credentials
using the current documented
[CI/CD authentication procedure](https://snapcraft.io/docs/snapcraft-authentication/).
Restrict the token to this snap and only the required upload/release
permissions and channels; set an expiry and rotate it.

Create a protected GitHub environment named `snap-store`, restrict deployments
to trusted main/tag refs, require a human reviewer, and add the export as its
`SNAPCRAFT_STORE_CREDENTIALS` secret. Do not make the secret available to
pull-request jobs. Keep `SNAP_AUTO_PUBLISH` unset (or `false`) until Store
ownership, interfaces, native runtime acceptance and listing review are
complete. To opt in to automated publication, set the repository variable
`SNAP_AUTO_PUBLISH=true`.

After opting in, an official published GitHub release triggers native build,
strict installation and smoke tests for both architectures before the separate
protected publishing job. The intended mapping is:

| GitHub input | Snap Store channel |
| --- | --- |
| Explicit workflow dispatch on main with `edge` | `latest/edge` |
| Published prerelease `vX.Y.Z-beta.N` | `latest/beta` |
| Published prerelease `vX.Y.Z-rc.N` | `latest/candidate` |
| Published non-prerelease `vX.Y.Z` | `latest/stable` |

The tag's base version must match CMake's project version. Pull requests,
forks, normal pushes and ordinary manual builds cannot publish. Store
publication runs serially, never in the build jobs. Snap Store reviews and
channel updates are external operations: if one architecture's upload/release
fails after the other succeeds, inspect both channel revisions in the Store
and reconcile them before claiming a complete release. The workflow never
silently suppresses a failed publication.

No Snap Store name registration, production credentials, upload or publication
is performed by this packaging change.

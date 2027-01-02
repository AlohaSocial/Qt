<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
# Acknowledgements

Aloha Social is licensed under the GNU GPL, version 3 or later
(`LICENSE`, `LICENSES/GPL-3.0-or-later.txt`). Every package ships the
`LICENSES/` directory, and Settings → About → Licences shows the same texts
with the versions the running app was built against (docs/11 §7).

| Component | Licence | Text | Linked |
|---|---|---|---|
| Qt 6 (Core, Gui, Quick, Quick Controls, Network, Sql, Widgets, DBus, Multimedia) | LGPL-3.0-only | `LGPL-3.0-only.txt` (with the GPL text it builds on) | dynamically |
| libmpv | LGPL-2.1-or-later in the Flatpak, GPL-2.0-or-later as built by Homebrew, Ubuntu and mpv-winbuild (macOS, AppImage, Windows) | `LGPL-2.1-or-later.txt`, `GPL-3.0-or-later.txt` | dynamically |
| FFmpeg, through libmpv | LGPL-2.1-or-later in the Flatpak, GPL-3.0-or-later in the same three packages | the same | dynamically |
| OpenSSL (libcrypto), which checks the signature of the Aloha Directory's list | Apache-2.0 | `Apache-2.0.txt` | dynamically |

Settings → About shows the licence the loaded libmpv and FFmpeg report about
themselves.

The Flatpak also includes libass (ISC), libplacebo (LGPL-2.1-or-later) and
libmpv's original copyright and licence notices under
`/app/share/licenses/com.nextcloud.AlohaSocial/`, including the notices for
libplacebo's generated OpenGL code, fast_float and Vulkan headers. The
Flatpak's `/app/manifest.json` identifies the module sources and revisions.
Other package recipes identify their bundled sources in
`THIRD-PARTY-SOURCES.txt` where that file is included.

The app bundles no fonts and no third-party icon set: icons come from the
platform (SF Symbols, Segoe Fluent Icons, the freedesktop icon theme), and
the app icon is the project's own.

## Using other builds of these libraries

Qt, libmpv and OpenSSL are separate files in every package and can be replaced.
The package recipes are in `app/packaging/` and `.github/workflows/release.yml`,
so a package can also be built again with other versions of them (docs/11 §7).

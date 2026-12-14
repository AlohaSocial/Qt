<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
# Acknowledgements

Aloha Social is licensed under the GNU GPL, version 3 or later
(`LICENSE`, `LICENSES/GPL-3.0-or-later.txt`). Every package ships the
`LICENSES/` directory, and Settings → About → Licences shows the same texts
with the versions the running app was built against (docs/11 §7).

| Component | Licence | Text | Linked |
|---|---|---|---|
| Qt 6 (Core, Gui, Quick, Quick Controls, Network, Sql, Widgets, DBus, Multimedia) | LGPL-3.0-only | `LGPL-3.0-only.txt` (with the GPL text it builds on) | dynamically |
| libmpv | LGPL-2.1-or-later (the `--enable-lgpl` build) | `LGPL-2.1-or-later.txt` | dynamically |
| FFmpeg, through libmpv | LGPL-2.1-or-later (an LGPL build) | `LGPL-2.1-or-later.txt` | dynamically |

The app bundles no fonts and no third-party icon set: icons come from the
platform (SF Symbols, Segoe Fluent Icons, the freedesktop icon theme), and
the app icon is the project's own.

## Relinking (LGPL)

Qt and libmpv are linked dynamically in every shipped build. Each release
publishes the Qt and libmpv build configurations it used and a script that
rebuilds the package against a replacement library (docs/11 §7, item 3).

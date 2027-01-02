#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Relocate distro desktop assets into the strict snap's immutable tree."""
import os
import pathlib
import sys


def relocate(root: pathlib.Path) -> None:
    icons = root / "usr/share/icons"
    # adwaita-icon-theme contains cursors but creates its default theme through
    # update-alternatives (not run when Snapcraft extracts stage .debs).
    default_theme = icons / "default/index.theme"
    default_theme.parent.mkdir(parents=True, exist_ok=True)
    default_theme.unlink(missing_ok=True)
    default_theme.write_text("[Icon Theme]\nInherits=Adwaita\n")
    (root / "data-dir/icons").mkdir(parents=True, exist_ok=True)

    fonts = root / "etc/fonts/fonts.conf"
    config = fonts.read_text()
    marker = "<dir>/usr/share/fonts</dir>"
    if marker not in config:
        raise ValueError("unexpected distribution fontconfig font directory")
    # Keep permitted system font paths and add the stage's own fonts, without
    # a build-machine or snap-revision-specific absolute path.
    relative = '<dir prefix="relative">../../usr/share/fonts</dir>'
    if relative not in config:
        config = config.replace(marker, marker + "\n\t" + relative, 1)
        fonts.write_text(config)

    # Core26's /etc/fonts/conf.d points to absolute /usr/share/fontconfig
    # paths. Inside the snap that resolves to the base, not the stage's alias
    # rules. Rebase only known distro config links; preserve relative links.
    prefix = "/usr/share/fontconfig/conf.avail/"
    for link in sorted((root / "etc/fonts/conf.d").glob("*.conf")):
        if not link.is_symlink():
            continue
        target = os.readlink(link)
        if not target.startswith(prefix):
            continue
        staged_target = root / target.lstrip("/")
        if not staged_target.is_file():
            raise ValueError(f"missing staged fontconfig alias: {target}")
        link.unlink()
        link.symlink_to(os.path.relpath(staged_target, link.parent))


if __name__ == "__main__":
    relocate(pathlib.Path(sys.argv[1]))

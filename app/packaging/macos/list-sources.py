#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""11 §7 — where the source of the bundled Homebrew libraries is.

Usage: list-sources.py "Aloha Social.app"

FFmpeg, mpv and others are under the GPL or LGPL: whoever hands out the
binaries says where the exact source is.
"""
import json
import pathlib
import subprocess
import sys

homebrew = pathlib.Path(subprocess.run(["brew", "--prefix"], check=True, capture_output=True,
                                       text=True).stdout.strip())
names = set()
for library in (pathlib.Path(sys.argv[1]) / "Contents/Frameworks").glob("*.dylib"):
    found = [homebrew / "lib" / library.name, *homebrew.glob(f"opt/*/lib/{library.name}")]
    for parts in (path.resolve().parts for path in found if path.exists()):
        if "Cellar" in parts:
            names.add(parts[parts.index("Cellar") + 1])
            break

print("Aloha Social carries these libraries, built by Homebrew (https://brew.sh)")
print("from the sources named here. The build instructions are in")
print("https://github.com/Homebrew/homebrew-core. Aloha Social's own source is at")
print("https://github.com/AlohaSocial/Desktop, Qt's at https://download.qt.io.")
if names:
    answer = subprocess.run(["brew", "info", "--json=v2", "--formula", *sorted(names)],
                            check=True, capture_output=True, text=True).stdout
    for formula in json.loads(answer)["formulae"]:
        stable = formula["urls"]["stable"]
        proof = stable.get("checksum") or stable.get("revision") or ""
        print(f"\n{formula['name']} {formula['versions']['stable']} ({formula['license']})")
        print(f"  {stable['url']}\n  {proof}")

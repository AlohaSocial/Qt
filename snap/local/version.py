#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Derive a validated package version from the checked-out project."""
import argparse
import pathlib
import re

ROOT = pathlib.Path(__file__).resolve().parents[2]


def version(root=ROOT, tag=None):
    text = (root / "CMakeLists.txt").read_text()
    match = re.search(r"project\(AlohaSocial\s+VERSION\s+(\d+\.\d+\.\d+)\b", text)
    if not match:
        raise ValueError("Cannot find project version")
    base = match.group(1)
    if tag:
        candidate = tag.removeprefix("v")
        if not re.fullmatch(re.escape(base) + r"(?:-(?:beta|rc)\.[0-9]+)?", candidate):
            raise ValueError("Release tag does not match the project version")
    else:
        candidate = base
    if len(candidate) > 32:
        raise ValueError("Snap version exceeds 32 characters")
    return candidate


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--tag")
    args = parser.parse_args()
    version_file = ROOT / "snap" / "release-version"
    tag = args.tag or (version_file.read_text().strip() if version_file.exists() else None)
    print(version(tag=tag))

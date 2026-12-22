#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# 11 §7 — the AppImage, from the directory make-appdir.py wrote.
#
#   make-appimage.sh APPDIR OUTPUT.AppImage
#
# Both tools are pinned releases of the AppImage project.
set -euo pipefail

appdir=$(cd "$1" && pwd)
output=$2
tools=$(mktemp -d)
trap 'rm -rf "$tools"' EXIT

fetch() {
    curl --location --fail --silent --show-error --retry 5 --retry-all-errors -o "$tools/$1" "$3"
    echo "$2  $tools/$1" | sha256sum --check --quiet
}

fetch appimagetool ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0 \
    https://github.com/AppImage/appimagetool/releases/download/1.9.1/appimagetool-x86_64.AppImage
fetch runtime 2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d \
    https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64
chmod +x "$tools/appimagetool"

ARCH=x86_64 "$tools/appimagetool" --appimage-extract-and-run --no-appstream \
    --runtime-file "$tools/runtime" "$appdir" "$output"

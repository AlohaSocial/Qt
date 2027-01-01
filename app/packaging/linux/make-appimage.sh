#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# 11 §7 — the AppImage, from the directory make-appdir.py wrote.
#
#   make-appimage.sh APPDIR OUTPUT.AppImage [x86_64|aarch64]
#
# Both tools are pinned releases of the AppImage project.
set -euo pipefail

appdir=$(cd "$1" && pwd)
output=$2
arch=${3:-$(uname -m)}
case "$arch" in
    x86_64)
        tool_hash=ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0
        runtime_hash=2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d
        ;;
    aarch64)
        tool_hash=f0837e7448a0c1e4e650a93bb3e85802546e60654ef287576f46c71c126a9158
        runtime_hash=00cbdfcf917cc6c0ff6d3347d59e0ca1f7f45a6df1a428a0d6d8a78664d87444
        ;;
    *) echo "Unsupported AppImage architecture: $arch" >&2; exit 1 ;;
esac
if [ "$arch" != "$(uname -m)" ]; then
    echo "Build AppImages natively on $arch, not $(uname -m)." >&2
    exit 1
fi
tools=$(mktemp -d)
trap 'rm -rf "$tools"' EXIT

fetch() {
    curl --location --fail --silent --show-error --retry 5 --retry-all-errors -o "$tools/$1" "$3"
    echo "$2  $tools/$1" | sha256sum --check --quiet
}

fetch appimagetool "$tool_hash" \
    "https://github.com/AppImage/appimagetool/releases/download/1.9.1/appimagetool-$arch.AppImage"
fetch runtime "$runtime_hash" \
    "https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-$arch"
chmod +x "$tools/appimagetool"

ARCH="$arch" "$tools/appimagetool" --appimage-extract-and-run --no-appstream \
    --runtime-file "$tools/runtime" "$appdir" "$output"

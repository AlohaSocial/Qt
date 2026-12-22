#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# 11 §7 — the disk image: the built app with Qt and libmpv inside, signed.
#
#   package.sh BUILD_DIR OUTPUT.dmg
#
# With CODESIGN_IDENTITY ("Developer ID Application: …") the app is signed for
# the hardened runtime, and with NOTARY_KEY, NOTARY_KEY_ID and NOTARY_ISSUER
# (an App Store Connect API key, the path to its .p8 file first) notarised and
# stapled. Without them it is signed ad hoc: it runs, but macOS warns, and the
# person has to allow it in System Settings.
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
source_dir=$(cd "$here/../../.." && pwd)
build=$(cd "$1" && pwd)
output=$2
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
app="$stage/Aloha Social.app"

ditto "$build/bin/alohasocial.app" "$app"
options=(-verbose=1)
# Everything is signed below, once it is complete. Older versions cannot be
# told to leave that to us.
help=$(macdeployqt --help 2>&1 || true)   # it calls that an error
if [[ $help == *-no-codesign* ]]; then
    options+=(-no-codesign)
fi
macdeployqt "$app" -qmldir="$source_dir/app/qml" -qmldir="$source_dir/app/style" "${options[@]}"
# Qt's own words, "Cancel" and the like. macdeployqt leaves them out.
qm=$(qtpaths --query QT_INSTALL_TRANSLATIONS)/qtbase_de.qm
if [ -f "$qm" ]; then
    mkdir -p "$app/Contents/Resources/translations"
    cp "$qm" "$app/Contents/Resources/translations/"
fi
# The one from the build points into the build folder.
cat >"$app/Contents/Resources/qt.conf" <<'EOF'
[Paths]
Plugins = PlugIns
QmlImports = Resources/qml
Translations = Resources/translations
EOF
# The app uses SQLite; the other drivers want libraries nobody has.
find "$app/Contents/PlugIns/sqldrivers" -name '*.dylib' ! -name '*sqlite*' -delete
"$here/bundle-dylibs.py" "$app"

licences="$app/Contents/Resources/Licences"
mkdir -p "$licences"
cp "$source_dir"/LICENSES/* "$source_dir/ACKNOWLEDGEMENTS.md" "$licences/"
"$here/list-sources.py" "$app" >"$licences/THIRD-PARTY-SOURCES.txt"

# Inside out: every library, every framework, then the app around them.
if [ -n "${CODESIGN_IDENTITY:-}" ]; then
    sign=(codesign --force --timestamp --options runtime --sign "$CODESIGN_IDENTITY")
else
    # The hardened runtime refuses libraries without a team, so not here.
    sign=(codesign --force --sign -)
fi
find "$app/Contents" -type f -name '*.dylib' -print0 | xargs -0 "${sign[@]}"
find "$app/Contents/Frameworks" -maxdepth 1 -name '*.framework' -print0 | xargs -0 "${sign[@]}"
"${sign[@]}" --entitlements "$here/AlohaSocial.entitlements" "$app"
codesign --verify --deep --strict "$app"

notarise() {
    xcrun notarytool submit "$1" --wait --key "$NOTARY_KEY" \
        --key-id "$NOTARY_KEY_ID" --issuer "$NOTARY_ISSUER"
}
if [ -n "${CODESIGN_IDENTITY:-}" ] && [ -n "${NOTARY_KEY:-}" ]; then
    ditto -c -k --keepParent "$app" "$stage/app.zip"
    notarise "$stage/app.zip"
    xcrun stapler staple "$app"
fi

mkdir "$stage/image"
mv "$app" "$stage/image/"
ln -s /Applications "$stage/image/Applications"
hdiutil create -quiet -ov -fs HFS+ -format UDZO -volname "Aloha Social" \
    -srcfolder "$stage/image" "$output"
if [ -n "${CODESIGN_IDENTITY:-}" ]; then
    codesign --force --timestamp --sign "$CODESIGN_IDENTITY" "$output"
    if [ -n "${NOTARY_KEY:-}" ]; then
        notarise "$output"
        xcrun stapler staple "$output"
    fi
fi
echo "$output"

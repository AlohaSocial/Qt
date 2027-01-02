#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Smoke the package just installed on a clean Fedora/openSUSE build runner.
# Usage: smoke-installed.sh <expected-upstream-version> <evidence-directory>
# Requires python3, Xvfb/xvfb-run, xauth, a software OpenGL driver and
# dbus-run-session in the disposable test environment, not in the RPM payload.
set -eu
if [ "$#" -ne 2 ]; then
    echo "Usage: $0 <expected-upstream-version> <evidence-directory>" >&2
    exit 2
fi
version=$1
out=$2
mkdir -p "$out"
out=$(cd "$out" && pwd)
# No inherited Qt SDK, profile, real account, desktop session, or system bus.
root=$(mktemp -d)
trap 'rm -rf "$root"' EXIT
trap 'exit 1' HUP INT TERM
export HOME="$root/home"
export XDG_CONFIG_HOME="$root/config"
export XDG_DATA_HOME="$root/data"
export XDG_CACHE_HOME="$root/cache"
export XDG_STATE_HOME="$root/state"
export XDG_RUNTIME_DIR="$root/runtime"
export ALOHA_SETTINGS_DIR="$root/settings"
mkdir -p "$HOME" "$XDG_CONFIG_HOME" "$XDG_DATA_HOME" "$XDG_CACHE_HOME" \
    "$XDG_STATE_HOME" "$XDG_RUNTIME_DIR" "$ALOHA_SETTINGS_DIR"
chmod 0700 "$XDG_RUNTIME_DIR"
unset QT_PLUGIN_PATH QML_IMPORT_PATH QML2_IMPORT_PATH QT_QPA_PLATFORMTHEME \
    QT_QUICK_BACKEND QSG_RHI_BACKEND QT_SCALE_FACTOR \
    ALOHA_LOOK ALOHA_METAL || true
export DBUS_SYSTEM_BUS_ADDRESS="unix:path=$root/no-system-bus"
export QT_QPA_PLATFORM=xcb
export LIBGL_ALWAYS_SOFTWARE=1

# Verify the installed files are provided by this package, not the build tree.
test "$(rpm -q --queryformat '%{VERSION}' aloha-social)" = "$version"
test "$(rpm -q --queryformat '%{ARCH}' aloha-social)" = "$(uname -m)"
rpm -V aloha-social
for file in /usr/bin/alohasocial \
    /usr/share/applications/com.nextcloud.AlohaSocial.desktop \
    /usr/share/metainfo/com.nextcloud.AlohaSocial.metainfo.xml \
    /usr/share/icons/hicolor/scalable/apps/com.nextcloud.AlohaSocial.svg \
    /usr/share/icons/hicolor/symbolic/apps/com.nextcloud.AlohaSocial-symbolic.svg \
    /usr/share/licenses/aloha-social/GPL-3.0-or-later.txt; do
    test -s "$file"
    test "$(rpm -qf --queryformat '%{NAME}' "$file")" = aloha-social
done
rpm -ql aloha-social > "$out/rpm-files.txt"
rpm -q --requires aloha-social > "$out/rpm-requires.txt"
/usr/bin/alohasocial --version > "$out/version.txt"
grep -Fx "Aloha Social $version" "$out/version.txt"
# The production executable renders the signed-out window. Requiring a real
# X11 framebuffer and software OpenGL also catches missing QPA/QML plugins.
# Never contact any actual Fediverse or Nextcloud server.
if ! timeout 45s dbus-run-session -- xvfb-run -a -s '-screen 0 1600x1000x24' \
    /usr/bin/alohasocial --screenshot "$out/installed-app.png" \
    > "$out/installed-app.log" 2>&1; then
    cat "$out/installed-app.log" >&2
    exit 1
fi
if grep -E 'QQmlApplicationEngine failed to load component|Failed to create OpenGL context' \
    "$out/installed-app.log"; then
    exit 1
fi
python3 - "$out/installed-app.png" <<'PY'
import pathlib
import struct
import sys

path = pathlib.Path(sys.argv[1])
with path.open('rb') as png:
    header = png.read(24)
if len(header) != 24 or header[:8] != b'\x89PNG\r\n\x1a\n' or header[12:16] != b'IHDR':
    raise SystemExit('Missing or invalid native screenshot')
width, height = struct.unpack('>II', header[16:24])
if width < 480 or height < 420 or path.stat().st_size < 4096:
    raise SystemExit(f'Unexpected screenshot size: {width}x{height}, {path.stat().st_size} bytes')
print(f'Native installed application screenshot: {width}x{height}')
PY

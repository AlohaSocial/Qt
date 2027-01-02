#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""11 §7 — the directory an AppImage is made of.

Usage: make-appdir.py BUILD_DIR APPDIR

Installs the build into APPDIR/usr and puts Qt, libmpv and what they need
beside it. Needs qtpaths of the Qt that was built with on the path, patchelf,
and dpkg for the list of sources, so it runs on Debian or Ubuntu.
"""
import json
import os
import pathlib
import re
import shutil
import subprocess
import sys

SOURCE = pathlib.Path(__file__).resolve().parents[3]

# These come from the desktop: the C library, the graphics drivers and what
# they talk to, and what reads the system's own configuration. A copy of
# another version breaks one of them (the AppImage project's exclude list).
HOST = re.compile(r"""^(
    ld-linux.* | lib(c|m|dl|rt|pthread|resolv|util|nsl|anl|mvec|stdc\+\+|gcc_s)
  | lib(GL|EGL|GLX|OpenGL|GLdispatch|GLESv2|glapi|gbm|drm.*|vulkan|OpenCL)
  | libva.* | libvdpau | libasound | libjack | libpipewire.*
  | lib(X11|X11-xcb|xcb|xcb-dri2|xcb-dri3|Xau|Xdmcp) | libwayland-.*
  | lib(fontconfig|freetype|harfbuzz|fribidi|expat|z)
  | lib(com_err|gpg-error|p11-kit|usb-1\.0|uuid|dbus-1|systemd|udev)
)\.so.*$""", re.VERBOSE)

PLUGINS = {
    "platforms": "libq(xcb|wayland).*", "platformthemes": ".*", "platforminputcontexts": ".*",
    "xcbglintegrations": ".*", "wayland-.*": ".*", "imageformats": ".*", "iconengines": ".*",
    "sqldrivers": "libqsqlite.*", "tls": ".*", "networkinformation": ".*", "multimedia": ".*",
}


def run(*args):
    return subprocess.run(args, check=True, capture_output=True, text=True).stdout


def is_elf(path):
    if path.is_symlink() or not path.is_file():
        return False
    with open(path, "rb") as handle:
        return handle.read(4) == b"\x7fELF"


def qt(key):
    return pathlib.Path(run("qtpaths", "--query", key).strip())


def copy_plugins(target):
    for category in sorted(qt("QT_INSTALL_PLUGINS").iterdir()):
        wanted = next((files for name, files in PLUGINS.items()
                       if re.fullmatch(name, category.name)), None)
        if wanted is None:
            continue
        for plugin in category.glob("*.so"):
            if re.fullmatch(wanted, plugin.name):
                (target / category.name).mkdir(parents=True, exist_ok=True)
                shutil.copy2(plugin, target / category.name)


def copy_qml(target):
    scanner, imports = qt("QT_INSTALL_LIBEXECS") / "qmlimportscanner", qt("QT_INSTALL_QML")
    found = json.loads(run(str(scanner), "-rootPath", str(SOURCE / "app/qml"),
                           "-rootPath", str(SOURCE / "app/style"), "-importPath", str(imports)))
    modules = {pathlib.Path(entry["path"]) for entry in found
               if entry.get("path") and pathlib.Path(entry["path"]).is_relative_to(imports)}
    for module in sorted(modules):
        shutil.copytree(module, target / module.relative_to(imports), dirs_exist_ok=True,
                        ignore=shutil.ignore_patterns("designer", "*.qmltypes"))
    return modules


def needed(path):
    """Library name to the file the loader finds for it, and what it does not find."""
    found, missing = {}, []
    for line in run("ldd", str(path)).splitlines():
        match = re.match(r"\s*(\S+) => (\S+)", line)
        if match and match.group(2) == "not":
            missing.append(match.group(1))
        elif match:
            found[match.group(1)] = pathlib.Path(match.group(2))
    return found, missing


def copy_libraries(usr):
    """Copies what is needed into usr/lib; returns the files copied from."""
    library_dir = usr / "lib"
    library_dir.mkdir(exist_ok=True)
    before = os.environ.get("LD_LIBRARY_PATH", "")
    os.environ["LD_LIBRARY_PATH"] = f"{qt('QT_INSTALL_LIBS')}:{before}".rstrip(":")
    copied, problems = {}, []
    for user in [p for p in usr.rglob("*") if is_elf(p)]:
        # ldd follows the whole tree of dependencies already.
        found, missing = needed(user)
        problems += [f"{user.relative_to(usr)}: {name} was not found" for name in missing
                     if not HOST.match(name)]
        for name, source in found.items():
            if name not in copied and not HOST.match(name):
                shutil.copy2(source.resolve(), library_dir / name)
                copied[name] = source.resolve()
    # The app links OpenSSL's libcrypto, and Qt opens its libssl by name. One of
    # them from here and the other from the desktop leaves Qt without TLS.
    for name in [n for n in copied if n.startswith("libcrypto.so")]:
        partner = name.replace("libcrypto", "libssl")
        source = copied[name].with_name(partner)
        if partner not in copied and source.exists():
            shutil.copy2(source.resolve(), library_dir / partner)
            copied[partner] = source.resolve()
        elif partner not in copied:
            problems.append(f"{partner} was not found beside {name}")
    for path in [p for p in usr.rglob("*") if is_elf(p)]:
        up = os.path.relpath(library_dir, path.parent)
        run("patchelf", "--set-rpath", "$ORIGIN" if up == "." else f"$ORIGIN/{up}", str(path))
    return copied, problems


def package_of(path):
    # /lib is /usr/lib, and dpkg knows only one of the two names.
    for name in (str(path), str(path).replace("/usr/lib/", "/lib/", 1)):
        answer = subprocess.run(["dpkg", "-S", name], capture_output=True, text=True, check=False)
        if answer.returncode == 0:
            return answer.stdout.split(": ")[0].split(", ")[0]
    return None


def write_sources(copied, target):
    packages = {package_of(source) for source in copied.values()} - {None}
    sources = {run("dpkg-query", "-W", "-f", "${source:Package}/${source:Version}", package)
               for package in packages}
    lines = ["Aloha Social carries these libraries. Its own source is at",
             "https://github.com/AlohaSocial/Desktop, Qt's at https://download.qt.io.",
             "", "From Ubuntu, with the source of each package:", ""]
    lines += [f"  https://launchpad.net/ubuntu/+source/{name}" for name in sorted(sources)]
    target.write_text("\n".join(lines) + "\n", encoding="utf-8")


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    build, appdir = (pathlib.Path(arg).resolve() for arg in sys.argv[1:3])
    if appdir.exists():
        sys.exit(f"{appdir} exists already")
    usr = appdir / "usr"
    run("cmake", "--install", str(build), "--prefix", str(usr))
    copy_plugins(usr / "plugins")
    modules = copy_qml(usr / "qml")
    (usr / "translations").mkdir()
    for catalog in qt("QT_INSTALL_TRANSLATIONS").glob("qtbase_de.qm"):
        shutil.copy2(catalog, usr / "translations")
    (usr / "bin/qt.conf").write_text(
        "[Paths]\nPrefix=..\nLibraries=lib\nPlugins=plugins\nQmlImports=qml\n"
        "Translations=translations\n", encoding="utf-8")
    copied, problems = copy_libraries(usr)
    write_sources(copied, usr / "share/licenses/alohasocial/THIRD-PARTY-SOURCES.txt")

    # What appimagetool and file managers look for at the top.
    app_id = "com.nextcloud.AlohaSocial"
    icon = f"usr/share/icons/hicolor/256x256/apps/{app_id}.png"
    (appdir / "AppRun").symlink_to("usr/bin/alohasocial")
    (appdir / f"{app_id}.desktop").symlink_to(f"usr/share/applications/{app_id}.desktop")
    (appdir / f"{app_id}.png").symlink_to(icon)
    (appdir / ".DirIcon").symlink_to(icon)

    print(f"{len(copied)} libraries, {len(modules)} QML modules")
    if problems:
        sys.exit("\n".join(problems))


if __name__ == "__main__":
    main()

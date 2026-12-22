#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""11 §7 — makes an app bundle stand on its own.

Usage: bundle-dylibs.py "Aloha Social.app"

Runs after macdeployqt. Copies every library that is still referenced outside
the bundle into Contents/Frameworks, points all references into the bundle,
and then checks the result: nothing may refer to Homebrew or to a build tree,
and nothing may need a newer macOS than Info.plist promises.
"""
import argparse
import pathlib
import plistlib
import re
import shutil
import subprocess
import sys

SYSTEM = ("/usr/lib/", "/System/")
MAGIC = {b"\xcf\xfa\xed\xfe", b"\xca\xfe\xba\xbe"}


def run(*args):
    return subprocess.run(args, check=True, capture_output=True, text=True).stdout


def is_macho(path):
    if path.is_symlink() or not path.is_file():
        return False
    with open(path, "rb") as handle:
        return handle.read(4) in MAGIC


def references(path):
    """What the file links to, without its own name."""
    own = run("otool", "-D", str(path)).splitlines()[1:]
    lines = run("otool", "-L", str(path)).splitlines()
    found = [m.group(1) for m in (re.match(r"\s+(.+?) \(compat", line) for line in lines) if m]
    return [name for name in dict.fromkeys(found) if name not in own]


def rpaths(path):
    return re.findall(r"cmd LC_RPATH\n.*\n\s+path (.+?) \(offset", run("otool", "-l", str(path)))


def minimum_system(path):
    text = run("otool", "-l", str(path))
    found = re.findall(r"\bminos ([\d.]+)", text)
    found += re.findall(r"cmd LC_VERSION_MIN_MACOSX\n.*\n\s+version ([\d.]+)", text)
    return max((version(v) for v in found), default=(0,))


def version(text):
    return tuple(int(part) for part in text.split("."))


def inside(path, bundle):
    return bundle in path.resolve().parents


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("app", type=pathlib.Path)
    app = parser.parse_args().app.resolve()
    frameworks = app / "Contents/Frameworks"
    macos = app / "Contents/MacOS"
    frameworks.mkdir(exist_ok=True)

    # The file a copy came from, to resolve @loader_path and @rpath in it.
    origin = {}

    def resolve(name, user):
        """The real file a reference means, or None."""
        source = origin.get(user, user)
        candidates = []
        if name.startswith("@executable_path/"):
            candidates = [macos / name.split("/", 1)[1]]
        elif name.startswith("@loader_path/"):
            tail = name.split("/", 1)[1]
            candidates = [user.parent / tail, source.parent / tail]
        elif name.startswith("@rpath/"):
            tail = name.split("/", 1)[1]
            candidates = [frameworks / tail]
            for rpath in rpaths(user):
                rpath = rpath.replace("@executable_path", str(macos))
                candidates.append(pathlib.Path(rpath.replace("@loader_path", str(source.parent))) / tail)
        else:
            candidates = [pathlib.Path(name)]
        return next((c for c in candidates if c.exists()), None)

    queue = [p for p in app.rglob("*") if is_macho(p)]
    seen = set(queue)
    problems = []
    while queue:
        user = queue.pop()
        changes = []
        for name in references(user):
            if name.startswith(SYSTEM):
                continue
            target = resolve(name, user)
            if target is None:
                problems.append(f"{user.relative_to(app)}: {name} was not found")
                continue
            if inside(target, app):
                if name.startswith("@"):
                    continue
                relative = target.resolve().relative_to(frameworks)
            else:
                copy = frameworks / pathlib.Path(name).name
                if not copy.exists():
                    shutil.copy2(target.resolve(), copy)
                    copy.chmod(0o755)
                    run("install_name_tool", "-id", f"@rpath/{copy.name}", str(copy))
                if copy not in seen:
                    seen.add(copy)
                    origin[copy] = target.resolve()
                    queue.append(copy)
                relative = copy.relative_to(frameworks)
            changes += ["-change", name, f"@executable_path/../Frameworks/{relative}"]
        # Search paths of the build machine are of no use to anybody else.
        for rpath in rpaths(user):
            if rpath.startswith("/"):
                changes += ["-delete_rpath", rpath]
        if changes:
            run("install_name_tool", *changes, str(user))

    with open(app / "Contents/Info.plist", "rb") as handle:
        promised = version(plistlib.load(handle)["LSMinimumSystemVersion"])
    for path in sorted(p for p in app.rglob("*") if is_macho(p)):
        for name in references(path):
            if not name.startswith(SYSTEM) and (
                    not name.startswith("@") or resolve(name, path) is None):
                problems.append(f"{path.relative_to(app)}: still needs {name}")
        needed = minimum_system(path)
        if needed > promised:
            problems.append(f"{path.relative_to(app)}: needs macOS {'.'.join(map(str, needed))}, "
                            f"Info.plist promises {'.'.join(map(str, promised))}")

    print(f"{len(origin)} libraries copied, {len(seen)} files checked")
    if problems:
        print("\n".join(dict.fromkeys(problems)), file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Unit regression checks; real strict confinement is tested on native CI."""
import os
import pathlib
import platform
import runpy
import subprocess
import tempfile
import sys
import unittest

from release import select
from version import ROOT, version


class PackagingTest(unittest.TestCase):
    def test_project_and_release_version(self):
        base = version()
        self.assertEqual(version(tag=f"v{base}"), base)
        self.assertEqual(version(tag=f"v{base}-beta.1"), base + "-beta.1")
        self.assertEqual(version(tag=f"v{base}-rc.2"), base + "-rc.2")
        for bad in ["v99.99.99", base + "-nightly", base + "\nmalicious", base + "-rc." + "1" * 50]:
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                version(tag=bad)

    def test_release_channel(self):
        base = version()
        for event_tag, prerelease, channel in [
            (f"v{base}", "false", "stable"),
            (f"v{base}-beta.1", "true", "beta"),
            (f"v{base}-rc.1", "true", "candidate"),
        ]:
            self.assertEqual(select("release", event_tag, prerelease), (channel, event_tag))

    def test_untrusted_or_invalid_publish_requests(self):
        for event in ("pull_request", "push"):
            self.assertEqual(select(event, ref="refs/heads/main", manual_channel="edge"), ("none", ""))
        self.assertEqual(select("workflow_dispatch", ref="refs/heads/main", manual_channel="edge"), ("edge", ""))
        self.assertEqual(select("workflow_dispatch", ref="refs/heads/main", manual_channel="none"), ("none", ""))
        for kwargs in [
            {"ref": "refs/heads/feature", "manual_channel": "edge"},
            {"ref": "refs/heads/main", "manual_channel": "stable"},
        ]:
            with self.assertRaises(ValueError):
                select("workflow_dispatch", **kwargs)
        for tag, prerelease in [(f"v{version()}-rc.2", "false"), (f"v{version()}", "true"), ("", "false")]:
            with self.assertRaises(ValueError):
                select("release", tag, prerelease)

    def test_launcher_preserves_arguments_and_data_locations(self):
        with tempfile.TemporaryDirectory() as location:
            root = pathlib.Path(location)
            binary = root / "package/usr/bin/alohasocial"
            binary.parent.mkdir(parents=True)
            binary.write_text('#!/bin/sh\nprintf "%s\\n" "$XDG_CONFIG_HOME" "$XDG_DATA_HOME" "$XDG_CACHE_HOME" "$1" "$2" "$QT_QPA_PLATFORMTHEME" "$LD_LIBRARY_PATH"\n')
            binary.chmod(0o755)
            env = dict(os.environ, SNAP=str(root / "package"), SNAP_USER_DATA=str(root / "data"),
                       SNAP_USER_COMMON=str(root / "common"))
            for arch, triplet in [("amd64", "x86_64-linux-gnu"), ("arm64", "aarch64-linux-gnu")]:
                for existing in ["", "/gpu-provider"]:
                    with self.subTest(arch=arch, existing=existing):
                        env.update(SNAP_ARCH=arch, LD_LIBRARY_PATH=existing)
                        result = subprocess.check_output(
                            [ROOT / "snap/local/launch", "--compose", "https://example.test/a?b=c"],
                            env=env, text=True,
                        )
                        lib = f"{root}/package/usr/lib/{triplet}"
                        expected = (f"{existing}:" if existing else "") + f"{lib}:{lib}/pulseaudio:{lib}/libproxy:{root}/package/usr/lib"
                        self.assertEqual(result.splitlines(), [
                            str(root / "data/.config"), str(root / "data/.local/share"), str(root / "common/.cache"),
                            "--compose", "https://example.test/a?b=c", "xdgdesktopportal", expected,
                        ])
            self.assertTrue((root / "data/.config").is_dir())
            self.assertTrue((root / "common/.cache").is_dir())


    def test_launcher_preserves_themes_and_relocates_fonts(self):
        with tempfile.TemporaryDirectory() as location:
            root = pathlib.Path(location)
            package = root / "package"
            binary = package / "usr/bin/alohasocial"
            binary.parent.mkdir(parents=True)
            binary.write_text(
                '#!/bin/sh\nprintf "%s\\n" "$XDG_DATA_DIRS" "$XCURSOR_PATH" '
                '"${XCURSOR_THEME:-}" "${XCURSOR_SIZE:-}" "$FONTCONFIG_PATH" "$FONTCONFIG_FILE"\n')
            binary.chmod(0o755)
            env = dict(os.environ, SNAP=str(package), SNAP_USER_DATA=str(root / "data"),
                       SNAP_USER_COMMON=str(root / "common"), SNAP_ARCH="amd64",
                       XDG_DATA_DIRS="/existing/share", XCURSOR_THEME="Breeze", XCURSOR_SIZE="48")
            for previous in ["", "/existing/icons"]:
                with self.subTest(previous=previous):
                    env["XCURSOR_PATH"] = previous
                    result = subprocess.check_output([ROOT / "snap/local/launch"], env=env, text=True)
                    leading = f"{previous}:" if previous else ""
                    self.assertEqual(result.splitlines(), [
                        f"{package}/usr/share:{package}/data-dir:/existing/share",
                        f"{leading}{package}/data-dir/icons:{package}/usr/share/icons",
                        "Breeze", "48", f"{package}/etc/fonts", f"{package}/etc/fonts/fonts.conf",
                    ])

    def test_desktop_assets_relocate_absolute_fontconfig_links(self):
        relocate = runpy.run_path(str(ROOT / "snap/local/desktop-assets.py"))["relocate"]
        with tempfile.TemporaryDirectory() as location:
            root = pathlib.Path(location)
            fonts = root / "etc/fonts"
            configs = fonts / "conf.d"
            configs.mkdir(parents=True)
            fonts_file = fonts / "fonts.conf"
            fonts_file.write_text("<fontconfig><dir>/usr/share/fonts</dir></fontconfig>")
            staged = root / "usr/share/fontconfig/conf.avail"
            staged.mkdir(parents=True)
            (staged / "60-latin.conf").write_text("font aliases")
            linked = configs / "60-latin.conf"
            linked.symlink_to("/usr/share/fontconfig/conf.avail/60-latin.conf")
            relative = configs / "99-local.conf"
            relative.symlink_to("../local.conf")
            relocate(root)
            relocate(root)  # repeated build must not duplicate font paths
            self.assertEqual(linked.read_text(), "font aliases")
            self.assertEqual(os.readlink(relative), "../local.conf")
            self.assertEqual(fonts_file.read_text().count('<dir prefix="relative">../../usr/share/fonts</dir>'), 1)
            self.assertEqual((root / "usr/share/icons/default/index.theme").read_text(),
                             "[Icon Theme]\nInherits=Adwaita\n")
            self.assertTrue((root / "data-dir/icons").is_dir())

    @unittest.skipUnless(sys.platform == "linux", "ELF dynamic-loader regression is Linux-specific")
    def test_launcher_resolves_transitive_private_library(self):
        # Model the distro libpulse0/libproxy1v5 layout with native ELF
        # binaries and unique SONAMEs (not found via the host ld cache).
        architectures = {"x86_64": ("amd64", "x86_64-linux-gnu"),
                         "aarch64": ("arm64", "aarch64-linux-gnu")}
        arch, triplet = architectures[platform.machine()]
        with tempfile.TemporaryDirectory() as location:
            root = pathlib.Path(location)
            package = root / "package"
            binary = package / "usr/bin/alohasocial"
            binary.parent.mkdir(parents=True)
            lib = package / "usr/lib" / triplet
            (root / "private.c").write_text("int aloha_private(void) { return 42; }\n")
            (root / "public.c").write_text("int aloha_private(void); int aloha_call(void) { return aloha_private(); }\n")
            (root / "main.c").write_text("int aloha_call(void); int main(void) { return aloha_call() != 42; }\n")
            env = dict(os.environ, SNAP=str(package), SNAP_USER_DATA=str(root / "data"),
                       SNAP_USER_COMMON=str(root / "common"), SNAP_ARCH=arch)
            for subdir, prefix in [("pulseaudio", "pulsecommon"), ("libproxy", "pxbackend")]:
                with self.subTest(subdir=subdir):
                    private = lib / subdir
                    private.mkdir(parents=True)
                    private_name = f"lib{prefix}-aloha-snap-test.so"
                    public_name = f"libaloha-{prefix}-fixture.so"
                    subprocess.run(
                        ["cc", "-shared", "-fPIC", f"-Wl,-soname,{private_name}", "-o",
                         private / private_name, root / "private.c"], check=True,
                    )
                    subprocess.run(
                        ["cc", "-shared", "-fPIC", f"-Wl,-soname,{public_name}", "-o",
                         lib / public_name, root / "public.c", "-L", private, f"-l:{private_name}"], check=True,
                    )
                    subprocess.run(
                        ["cc", "-o", binary, root / "main.c", "-L", lib,
                         f"-l:{public_name}", f"-Wl,-rpath-link,{private}"], check=True,
                    )
                    # The old search path finds the public library but not
                    # its private dependency. Then use the actual launcher.
                    env["LD_LIBRARY_PATH"] = f"{lib}:{package}/usr/lib"
                    missing = subprocess.run([binary], env=env, capture_output=True, text=True)
                    self.assertNotEqual(missing.returncode, 0)
                    self.assertIn(private_name, missing.stderr)
                    # Preserve the existing GPU extension's search path.
                    env["LD_LIBRARY_PATH"] = "/gpu-provider"
                    subprocess.run([ROOT / "snap/local/launch"], env=env, check=True)


if __name__ == "__main__":
    unittest.main()

#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Unit regression checks; real strict confinement is tested on native CI."""
import os
import pathlib
import subprocess
import tempfile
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
                       SNAP_USER_COMMON=str(root / "common"), SNAP_ARCH="amd64", LD_LIBRARY_PATH="/gpu-provider")
            result = subprocess.check_output([ROOT / "snap/local/launch", "--compose", "https://example.test/a?b=c"], env=env, text=True)
            self.assertEqual(result.splitlines(), [
                str(root / "data/.config"), str(root / "data/.local/share"), str(root / "common/.cache"),
                "--compose", "https://example.test/a?b=c", "xdgdesktopportal", f"/gpu-provider:{root}/package/usr/lib/x86_64-linux-gnu:{root}/package/usr/lib",
            ])
            self.assertTrue((root / "data/.config").is_dir())
            self.assertTrue((root / "common/.cache").is_dir())


if __name__ == "__main__":
    unittest.main()

#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Local-only tests for OBS source generation, dry-run and mocked upload."""

import contextlib
import io
import json
import os
from pathlib import Path
import shutil
import subprocess as sp
import tempfile
import unittest
from unittest import mock
import xml.etree.ElementTree as ET

import release


class ReleaseTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.repo = self.root / "repo"
        self.repo.mkdir()
        self.env = os.environ.copy()
        self.env.update(GIT_AUTHOR_NAME="Packaging Test", GIT_AUTHOR_EMAIL="test@example.invalid",
                        GIT_COMMITTER_NAME="Packaging Test", GIT_COMMITTER_EMAIL="test@example.invalid",
                        GIT_AUTHOR_DATE="2026-12-01T10:00:00Z", GIT_COMMITTER_DATE="2026-12-01T10:00:00Z")
        self.git("init", "-q")
        (self.repo / "CMakeLists.txt").write_text("project(AlohaSocial\n    VERSION 1.2.3\n    LANGUAGES CXX)\n")
        (self.repo / "README.md").write_text("Synthetic package fixture\n")
        debian = self.repo / "debian"
        (debian / "source").mkdir(parents=True)
        (debian / "source/format").write_text("3.0 (quilt)\n")
        (debian / "control").write_text("Source: aloha-social\nSection: net\nPriority: optional\n"
                                       "Maintainer: Packaging Test <test@example.invalid>\n"
                                       "Standards-Version: 4.7.0\n\nPackage: aloha-social\nArchitecture: any\n"
                                       "Description: Local test fixture\n A test fixture.\n")
        (debian / "changelog").write_text("aloha-social (1.0.0-1) unstable; urgency=medium\n\n"
                                         "  * Initial fixture.\n\n"
                                         " -- Packaging Test <test@example.invalid>  Tue, 01 Dec 2026 10:00:00 +0000\n")
        (debian / "rules").write_text("#!/usr/bin/make -f\n%:\n\ttrue\n")
        (debian / "rules").chmod(0o755)
        linux = self.repo / "app/packaging/linux"
        linux.mkdir(parents=True)
        (linux / "com.nextcloud.AlohaSocial.metainfo.xml").write_text(
            '<component><releases><release version="1.2.3"/></releases></component>\n')
        rpm = self.repo / "app/packaging/rpm"
        rpm.mkdir(parents=True)
        (rpm / "aloha-social.spec").write_text("Name: aloha-social\nVersion: 1.0.0\nRelease: 1%{?dist}\n")
        self.git("add", ".")
        self.git("commit", "-qm", "fixture")
        self.commit = self.git("rev-parse", "HEAD")
        self.git("tag", "-a", "v1.2.3", "-m", "test release")

    def git(self, *args):
        return sp.check_output(["git", *args], cwd=self.repo, env=self.env, text=True).strip()

    def prepare(self, name="output", *, tag="v1.2.3"):
        output = self.root / name
        with contextlib.redirect_stdout(io.StringIO()):
            release.prepare(self.repo, self.commit, tag, output)
        return output

    def targets(self, items=None):
        path = self.root / "targets.json"
        if items is None:
            items = [{"repository": "Test_Debian", "architecture": arch,
                      "paths": [{"project": "Fake:Debian", "repository": "standard"}]}
                     for arch in ("x86_64", "aarch64")]
        path.write_text(json.dumps(items))
        return path

    def test_exact_commit_archive_and_reproducibility(self):
        # Uncommitted changes must never enter source packages.
        (self.repo / "README.md").write_text("Uncommitted secret test\n")
        (self.repo / "untracked").write_text("Untracked file\n")
        a, b = self.prepare("a"), self.prepare("b")
        ma, mb = release.validate_stage(a), release.validate_stage(b)
        self.assertEqual(ma, mb)
        self.assertEqual(ma["commit"], self.commit)
        self.assertEqual(ma["release_tag"], "v1.2.3")
        src = a / "aloha-social_1.2.3.orig.tar.gz"
        import tarfile
        with tarfile.open(src) as archive:
            self.assertNotIn("aloha-social-1.2.3/debian/changelog", archive.getnames())
            self.assertNotIn("aloha-social-1.2.3/untracked", archive.getnames())
            self.assertEqual(archive.extractfile("aloha-social-1.2.3/README.md").read(),
                             b"Synthetic package fixture\n")
        dsc = a / "aloha-social_1.2.3-1.dsc"
        extract = self.root / "unpacked"
        sp.run(["dpkg-source", "-x", str(dsc), str(extract)], check=True, capture_output=True)
        self.assertIn("aloha-social (1.2.3-1)", (extract / "debian/changelog").read_text())
        self.assertIn("Version:        1.2.3", (a / "aloha-social.spec").read_text())
        services = ET.parse(a / "_service").getroot()
        self.assertEqual(len(services), 5)

    def test_reject_bad_tags_and_commit(self):
        for tag in ["main", "v1.3.0", "v1.2.3-rc1", "../../bad"]:
            with self.assertRaises((release.ReleaseError, ValueError)):
                release.source_version(self.repo, self.commit, tag)
        with self.assertRaises(release.ReleaseError):
            release.source_version(self.repo, "HEAD", "v1.2.3")
        self.git("commit", "--allow-empty", "-qm", "other commit")
        with self.assertRaises(release.ReleaseError):
            release.source_version(self.repo, self.git("rev-parse", "HEAD"), "v1.2.3")

    def test_dry_run_no_credentials_or_network(self):
        stage = self.prepare(tag=None)
        with mock.patch.object(release, "check_public_release", side_effect=AssertionError("network")), \
             mock.patch.object(release, "command", side_effect=AssertionError("subprocess")):
            release.sync(stage, publish=False, tag=None, commit=None, targets_path=None)
        with self.assertRaises(release.ReleaseError):
            release.sync(stage, publish=True, tag=None, commit=self.commit, targets_path=self.targets())

    def test_checksum_and_unexpected_files(self):
        stage = self.prepare()
        (stage / "other.txt").write_text("unexpected")
        with self.assertRaisesRegex(release.ReleaseError, "Unexpected"):
            release.validate_stage(stage)
        (stage / "other.txt").unlink()
        (stage / "aloha-social.spec").write_text("tampered")
        with self.assertRaisesRegex(release.ReleaseError, "Checksum mismatch"):
            release.validate_stage(stage)

    def test_manifest_reproduction_detects_substituted_source(self):
        stage = self.prepare()
        original = release.validate_stage(stage)
        release.verify_provenance(self.repo, "v1.2.3", self.commit, original)
        # Even if an attacker adjusts all checksums in the stage and service,
        # the release commit produces different canonical source bytes.
        spec = stage / "aloha-social.spec"
        spec.write_text(spec.read_text() + "# changed content\n")
        release.write_service(stage, original["version"])
        updated = original.copy()
        updated["files"] = {name: release.digest(stage / name) for name in original["files"]}
        (stage / release.MANIFEST).write_text(json.dumps(updated))
        release.validate_stage(stage)
        with self.assertRaisesRegex(release.ReleaseError, "do not reproduce"):
            release.verify_provenance(self.repo, "v1.2.3", self.commit, updated)

    def test_project_targets_fail_closed(self):
        xml = '<project name="home:aloha-social"><repository name="Test_Debian">' \
              '<path project="Fake:Debian" repository="standard"/>' \
              '<arch>x86_64</arch><arch>aarch64</arch></repository></project>'
        release.verify_project_meta(xml, release.tested_targets(self.targets()))
        with self.assertRaisesRegex(release.ReleaseError, "Untested"):
            release.verify_project_meta(xml, {("Test_Debian", "x86_64", (("Fake:Debian", "standard"),))})
        with self.assertRaisesRegex(release.ReleaseError, "Untested"):
            release.verify_project_meta(xml.replace("Fake:Debian", "Wrong:Distribution"),
                                        release.tested_targets(self.targets()))
        with self.assertRaises(release.ReleaseError):
            release.verify_project_meta('<project name="wrong"/>', set())
        with self.assertRaises(release.ReleaseError):
            release.tested_targets(self.targets([{"repository": "../bad", "architecture": "x86_64"}]))

    def mock_upload(self, stage, *, previous=None, extra=False, configured_arch="x86_64"):
        """Simulate osc in an isolated temp dir, without a network or credential."""
        commands = []
        meta = '<project name="home:aloha-social"><repository name="Test_Debian">' \
               '<path project="Fake:Debian" repository="standard"/>' \
               f'<arch>{configured_arch}</arch></repository></project>'

        def osc(args, cwd, **kwargs):
            self.assertEqual(args[0], "osc")
            self.assertEqual(args[4], release.API)
            cmd = args[5:]
            commands.append(cmd)
            self.assertEqual(Path(args[2]).stat().st_mode & 0o777, 0o600)
            self.assertNotIn("OBS_PASSWORD", kwargs["env"])
            if cmd[:2] == ["meta", "prj"]:
                return meta
            if cmd[0] == "checkout":
                checkout = cwd / release.PROJECT / release.PACKAGE
                checkout.mkdir(parents=True)
                (checkout / ".osc").mkdir()
                if previous:
                    for p in previous.iterdir():
                        shutil.copyfile(p, checkout / p.name)
                if extra:
                    (checkout / "manually-kept.txt").write_text("Not managed")
                return ""
            if cmd[0] == "status":
                return "A files" if ["addremove"] in commands else ""
            if cmd[0] == "addremove":
                self.assertEqual(release.validate_stage(cwd, checkout=True), release.validate_stage(stage))
                return ""
            if cmd[0] == "commit":
                self.assertIn("--noservice", cmd)
                return "mock commit"
            raise AssertionError(cmd)

        with mock.patch.dict(os.environ, OBS_USERNAME="fixture-user", OBS_PASSWORD="not-a-real%secret"), \
             mock.patch.object(release, "check_public_release"), mock.patch.object(release, "verify_provenance"), \
             mock.patch.object(release, "command", side_effect=osc):
            release.sync(stage, publish=True, tag="v1.2.3", commit=self.commit,
                         targets_path=self.targets(), repo=self.repo)
        return commands

    def test_mock_upload_new_and_idempotent(self):
        stage = self.prepare()
        commands = self.mock_upload(stage)
        self.assertEqual([cmd[0] for cmd in commands].count("commit"), 1)
        same = self.mock_upload(stage, previous=stage)
        self.assertNotIn("commit", [cmd[0] for cmd in same])

    def test_mock_upload_unknown_source_and_untested_target_refused(self):
        stage = self.prepare()
        with self.assertRaises(release.ReleaseError):
            self.mock_upload(stage, extra=True)
        with self.assertRaisesRegex(release.ReleaseError, "Untested"):
            self.mock_upload(stage, configured_arch="ppc64le")
        with self.assertRaisesRegex(release.ReleaseError, "not a managed official release"):
            self.mock_upload(stage, previous=self.prepare("ci", tag=None))

    def test_official_tag_and_release_verification(self):
        response = io.BytesIO(json.dumps({"tag_name": "v1.2.3", "draft": False, "prerelease": False,
                                          "published_at": "2026-12-01"}).encode())
        with mock.patch.object(release, "git", return_value=f"{self.commit}\trefs/tags/v1.2.3^{{}}"), \
             mock.patch.object(release.urllib.request, "urlopen", return_value=response):
            release.check_public_release("v1.2.3", self.commit, self.root)
        with mock.patch.object(release, "git", return_value=""), \
             mock.patch.object(release.urllib.request, "urlopen", side_effect=AssertionError("unexpected")):
            with self.assertRaisesRegex(release.ReleaseError, "Official upstream tag"):
                release.check_public_release("v1.2.3", self.commit, self.root)


if __name__ == "__main__":
    unittest.main()

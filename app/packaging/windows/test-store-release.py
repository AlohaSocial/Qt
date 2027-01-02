#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Offline contract tests. Never call Partner Center or use real credentials."""
import copy
import importlib.util
import io
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
import zipfile

spec = importlib.util.spec_from_file_location("store_release", Path(__file__).with_name("store-release.py"))
m = importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)

VERSION = "1.2.3.0"
NAME = f"AlohaSocial-{VERSION}.msixbundle"
SHA = "a" * 40


def inner(arch, version=VERSION, publisher=m.PUBLISHER, language="de-DE"):
    stream = io.BytesIO()
    with zipfile.ZipFile(stream, "w") as archive:
        archive.writestr("AppxManifest.xml", f"""<Package xmlns="urn:package">
            <Identity Name="{m.IDENTITY}" Publisher="{publisher}" Version="{version}" ProcessorArchitecture="{arch}"/>
            <Dependencies><TargetDeviceFamily Name="Windows.Desktop"/></Dependencies>
            <Resources><Resource Language="en-US"/><Resource Language="{language}"/></Resources>
            </Package>""")
        for file in ("StoreLogo", "Square44x44Logo", "Square150x150Logo"):
            archive.writestr(f"Assets/{file}.png", b"fixture")
    return stream.getvalue()


def bundle(path, arches=("x64", "arm64"), wrong_inner=False):
    with zipfile.ZipFile(path, "w") as archive:
        entries = []
        for arch in arches:
            name = f"AlohaSocial-{VERSION}-{arch}.msix"
            entries.append(f'<Package Type="application" Version="{VERSION}" Architecture="{arch}" FileName="{name}"/>')
            archive.writestr(name, inner(arch, publisher="bad" if wrong_inner else m.PUBLISHER))
        archive.writestr("AppxMetadata/AppxBundleManifest.xml", f"""<Bundle xmlns="urn:bundle">
            <Identity Name="{m.IDENTITY}" Publisher="{m.PUBLISHER}" Version="{VERSION}"/>
            <Packages>{"".join(entries)}</Packages></Bundle>""")


def app(pending=None, published="123"):
    return {"id": m.STORE_ID, "packageIdentityName": m.IDENTITY,
            "publisherName": m.PUBLISHER, "packageFamilyName": m.FAMILY,
            "pendingApplicationSubmission": pending,
            "lastPublishedApplicationSubmission": {"id": published} if published else None}


def submission(version="1.2.2.0", status="Published"):
    return {
        "id": "123", "status": status, "fileUploadUrl": "https://example.invalid",
        "applicationCategory": "Social", "pricing": {"priceId": "Free"},
        "targetPublishMode": "Manual", "visibility": "Public",
        "listings": {"en-us": {"baseListing": {"description": "Original description",
                         "title": "Aloha Social", "images": [{"fileName": "screenshot.png", "fileStatus": "Uploaded"}]}},
                     "de-de": {"baseListing": {"description": "Originalbeschreibung"}}},
        "notesForCertification": "Original notes", "meetAccessibilityGuidelines": False,
        "packageDeliveryOptions": {"packageRollout": {"isPackageRollout": False}},
        "applicationPackages": [{"fileName": "old.msixbundle", "fileStatus": "Uploaded",
                                 "version": version, "targetDeviceFamilies": ["Windows.Desktop min version 10.0.17763.0"]}],
        "allowTargetFutureDeviceFamilies": {"Desktop": True, "Xbox": False},
    }


class FakeStore:
    def __init__(self, *, account=None, previous=None, failure=None):
        self.account = app() if account is None else account
        self.previous = submission() if previous is None else previous
        self.failure = failure
        self.calls = []
        self.updated = None

    def call(self, method, url, payload=None):
        self.calls.append((method, url))
        if self.failure == (method, url):
            raise m.ReleaseError("simulated failure")
        if (method, url) == ("GET", m.APP):
            return self.account
        if (method, url) == ("GET", m.APP + "/submissions/123"):
            return self.previous
        if (method, url) == ("POST", m.APP + "/submissions"):
            draft = copy.deepcopy(self.previous)
            draft.update(id="456", status="PendingCommit")
            return draft
        if (method, url) == ("PUT", m.APP + "/submissions/456"):
            self.updated = payload
            return dict(payload, id="456", status="PendingCommit")
        if (method, url) == ("POST", m.APP + "/submissions/456/commit"):
            return {"status": "CommitStarted"}
        if (method, url) == ("GET", m.APP + "/submissions/456/status"):
            return {"status": "PreProcessing"}
        raise AssertionError((method, url))

    def upload(self, url, path):
        self.calls.append(("UPLOAD", path.name))
        if self.failure == "upload":
            raise m.ReleaseError("simulated upload failure")


class StoreReleaseTests(unittest.TestCase):
    def test_version(self):
        self.assertEqual(m.version_from_tag("v1.2.3"), VERSION)
        for tag in ("v1.2.3-beta", "main", "v0.2.3", "v1.2.3.4", "v1.65536.3", "v1.02.3", "v1.2.3\n"):
            with self.subTest(tag=tag), self.assertRaises(m.ReleaseError):
                m.version_from_tag(tag)

    def test_renamed_upstream_is_required(self):
        self.assertEqual(m.REPO, "AlohaSocial/Desktop")
        for repository in ("AlohaSocial/Qt", "SchBenedikt/Qt", "Other/Desktop"):
            with self.subTest(repository=repository), patch.dict(m.os.environ, {"GITHUB_REPOSITORY": repository}):
                with patch.object(m, "gh_json") as api, self.assertRaises(m.ReleaseError):
                    m.trusted_release("v1.2.3")
                api.assert_not_called()

    def test_run_provenance(self):
        run = {"head_sha": SHA, "head_branch": "v1.2.3", "event": "push",
               "head_repository": {"full_name": m.REPO}, "repository": {"full_name": m.REPO},
               "path": ".github/workflows/store-windows.yml", "id": 3}
        for change in ({"head_sha": "b" * 40}, {"head_branch": "main"}, {"event": "pull_request"},
                       {"path": ".github/workflows/ci.yml"},
                       {"head_repository": {"full_name": "Other/Desktop"}},
                       {"repository": {"full_name": "AlohaSocial/Qt"}},
                       {"head_repository": {"full_name": "AlohaSocial/Qt"}}):
            self.assertIsNone(m.pick_run([dict(run, **change)], "v1.2.3", SHA))
        latest = dict(run, id=4, status="completed", conclusion="failure")
        self.assertEqual(m.pick_run([run, latest], "v1.2.3", SHA), latest)

    def test_latest_release_and_ancestry(self):
        release = {"tag_name": "v1.2.3", "draft": False, "prerelease": False, "published_at": "2027-01-01"}
        with patch.dict(m.os.environ, {"GITHUB_REPOSITORY": m.REPO}):
            with patch.object(m, "gh_json", side_effect=[release, {"sha": SHA}, {"status": "ahead"}]):
                self.assertEqual(m.trusted_release("v1.2.3"), SHA)
            with patch.object(m, "gh_json", side_effect=[release, {"sha": SHA}, {"status": "diverged"}]):
                with self.assertRaises(m.ReleaseError):
                    m.trusted_release("v1.2.3")
            with patch.object(m, "gh_json", return_value=dict(release, prerelease=True)):
                with self.assertRaises(m.ReleaseError):
                    m.trusted_release("v1.2.3")

    def test_bundle_enforces_both_architectures(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / NAME
            bundle(path)
            self.assertRegex(m.verify_bundle(path, VERSION), r"^[0-9a-f]{64}$")
            bundle(path, ("x64",))
            with self.assertRaises(m.ReleaseError):
                m.verify_bundle(path, VERSION)
            bundle(path, wrong_inner=True)
            with self.assertRaises(m.ReleaseError):
                m.verify_bundle(path, VERSION)

    def test_clone_preserves_metadata(self):
        draft = submission(status="PendingCommit")
        original = copy.deepcopy(draft)
        updated = m.update_payload(draft, NAME, VERSION)
        self.assertEqual(draft, original)
        for field in ("listings", "pricing", "visibility", "notesForCertification",
                      "meetAccessibilityGuidelines", "allowTargetFutureDeviceFamilies"):
            self.assertEqual(updated[field], original[field])
        self.assertEqual(updated["targetPublishMode"], "Immediate")
        self.assertEqual([p["fileStatus"] for p in updated["applicationPackages"]],
                         ["PendingDelete", "PendingUpload"])
        self.assertNotIn("fileUploadUrl", updated)

    def test_pending_or_first_submission_blocks_all_mutations(self):
        for account in (app(pending={"id": "999"}), app(published=None),
                        dict(app(), packageIdentityName="Wrong.App")):
            store = FakeStore(account=account)
            with self.assertRaises(m.ReleaseError):
                m.submit(store, Path(NAME), VERSION)
            self.assertEqual(store.calls, [("GET", m.APP)])

    def test_repeated_or_older_version(self):
        store = FakeStore(previous=submission(VERSION))
        m.submit(store, Path(NAME), VERSION)
        self.assertEqual([call[0] for call in store.calls], ["GET", "GET"])
        store = FakeStore(previous=submission("1.2.4.0"))
        with self.assertRaises(m.ReleaseError):
            m.submit(store, Path(NAME), VERSION)
        self.assertEqual([call[0] for call in store.calls], ["GET", "GET"])

    def test_other_device_family_rejected_before_creation(self):
        previous = submission()
        previous["applicationPackages"][0]["targetDeviceFamilies"] = ["Windows.Xbox min version 10.0.0.0"]
        store = FakeStore(previous=previous)
        with self.assertRaises(m.ReleaseError):
            m.submit(store, Path(NAME), VERSION)
        self.assertEqual([call[0] for call in store.calls], ["GET", "GET"])

    def test_commit_only_after_upload(self):
        store = FakeStore()
        m.submit(store, Path(NAME), VERSION)
        self.assertEqual([call[0] for call in store.calls],
                         ["GET", "GET", "POST", "PUT", "UPLOAD", "POST", "GET"])
        store = FakeStore(failure="upload")
        with self.assertRaises(m.ReleaseError):
            m.submit(store, Path(NAME), VERSION)
        self.assertNotIn(("POST", m.APP + "/submissions/456/commit"), store.calls)
        self.assertNotIn("DELETE", [call[0] for call in store.calls])

    def test_no_commit_on_put_error(self):
        store = FakeStore(failure=("PUT", m.APP + "/submissions/456"))
        with self.assertRaises(m.ReleaseError):
            m.submit(store, Path(NAME), VERSION)
        self.assertEqual([call[0] for call in store.calls], ["GET", "GET", "POST", "PUT"])

    def test_blob_upload_accepts_only_azure_and_zips_bundle(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / NAME
            path.write_bytes(b"synthetic bundle")
            store = object.__new__(m.Store)

            def inspect(host, method, url, headers, body, timeout):
                self.assertEqual(host, "account.blob.core.windows.net")
                self.assertEqual(method, "PUT")
                self.assertEqual(headers["x-ms-blob-type"], "BlockBlob")
                with zipfile.ZipFile(body) as zipped:
                    self.assertEqual(zipped.namelist(), [NAME])
                    self.assertEqual(zipped.read(NAME), b"synthetic bundle")
                return b""

            with patch.object(m, "request", side_effect=inspect) as request:
                store.upload("https://account.blob.core.windows.net/upload?sig=mock", path)
                self.assertEqual(request.call_count, 1)
                for url in ("http://account.blob.core.windows.net/upload?sig=mock",
                            "https://account.blob.core.windows.net.evil.example/upload?sig=mock",
                            "https://account.blob.core.windows.net@evil.example/upload?sig=mock"):
                    with self.assertRaises(m.ReleaseError):
                        store.upload(url, path)
                self.assertEqual(request.call_count, 1)


if __name__ == "__main__":
    unittest.main()

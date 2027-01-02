#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Release provenance, bundle validation and package-only Store submissions."""
import argparse
import copy
import hashlib
import http.client
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import time
import urllib.parse
import xml.etree.ElementTree as ET
import zipfile

REPO = "AlohaSocial/Desktop"
STORE_ID = "9N10XTQZTGKT"
IDENTITY = "AlohaSocial.AlohaSocial"
PUBLISHER = "CN=4CD82F92-1419-4A18-A236-A2052AAB5AFB"
FAMILY = "AlohaSocial.AlohaSocial_prdjeeytabjvg"
API = "manage.devcenter.microsoft.com"
APP = f"/v1.0/my/applications/{STORE_ID}"
WORKFLOW = "store-windows.yml"
ARCHES = {"x64", "arm64"}


class ReleaseError(Exception):
    pass


def require(condition, message):
    if not condition:
        raise ReleaseError(message)


def version_from_tag(tag):
    require(re.fullmatch(r"v[1-9][0-9]*\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)", tag),
            "Expected a stable vMAJOR.MINOR.PATCH tag")
    parts = tuple(map(int, tag[1:].split(".")))
    require(all(n <= 65535 for n in parts), "MSIX version component out of range")
    return tag[1:] + ".0"


def version_tuple(version):
    require(isinstance(version, str) and re.fullmatch(r"[0-9]+(?:\.[0-9]+){3}", version),
            "Unexpected Store package version; review in Partner Center")
    return tuple(map(int, version.split(".")))


def gh(*args):
    # No shell interpolation of release names or workflow data.
    return subprocess.check_output(["gh", *args], text=True)


def gh_json(path):
    return json.loads(gh("api", path))


def trusted_release(tag):
    version_from_tag(tag)
    require(os.environ.get("GITHUB_REPOSITORY") == REPO,
            "Release preparation is restricted to the upstream repository")
    release = gh_json(f"repos/{REPO}/releases/latest")
    require(release.get("tag_name") == tag and not release.get("draft")
            and not release.get("prerelease") and release.get("published_at"),
            "Only the latest published stable release may be submitted")
    sha = gh_json(f"repos/{REPO}/commits/{tag}")["sha"]
    require(re.fullmatch(r"[0-9a-f]{40}", sha), "Invalid release commit")
    comparison = gh_json(f"repos/{REPO}/compare/{sha}...main")
    require(comparison.get("status") in {"ahead", "identical"},
            "Release commit is not on upstream main")
    return sha


def pick_run(runs, tag, sha):
    candidates = [r for r in runs if r.get("head_sha") == sha
                  and r.get("head_branch") == tag
                  and r.get("event") in {"push", "workflow_dispatch"}
                  and (r.get("head_repository") or {}).get("full_name") == REPO
                  and (r.get("repository") or {}).get("full_name") == REPO
                  and r.get("path", "").split("@")[0] == ".github/workflows/" + WORKFLOW]
    # Do not silently use older green runs if the latest attempt failed.
    return max(candidates, key=lambda r: int(r["id"]), default=None)


def locate_build(tag, sha):
    deadline = time.monotonic() + 100 * 60
    dispatched = False
    start = time.monotonic()
    require(gh_json(f"repos/{REPO}/actions/workflows/{WORKFLOW}").get("state") == "active",
            "The Store package workflow must be merged and active first")
    while time.monotonic() < deadline:
        runs = gh_json(f"repos/{REPO}/actions/workflows/{WORKFLOW}/runs?head_sha={sha}&per_page=100")
        run = pick_run(runs["workflow_runs"], tag, sha)
        if run and run["status"] == "completed":
            require(run["conclusion"] == "success", "Store package build failed; inspect its checks")
            return str(run["id"])
        # Releases created through the API or UI may not start a push workflow.
        # Dispatch only when no matching run exists, never rerun a failed build.
        if not run and not dispatched and time.monotonic() - start > 120:
            gh("workflow", "run", WORKFLOW, "--repo", REPO, "--ref", tag)
            dispatched = True
        time.sleep(20)
    raise ReleaseError("Timed out waiting for the release's Store package build")


def identity(element, version):
    require(element is not None and element.get("Name") == IDENTITY
            and element.get("Publisher") == PUBLISHER and element.get("Version") == version,
            "Package name, publisher or version does not match Aloha Social")


def verify_bundle(path, version):
    require(path.name == f"AlohaSocial-{version}.msixbundle", "Unexpected bundle file name")
    with zipfile.ZipFile(path) as archive:
        manifest = ET.fromstring(archive.read("AppxMetadata/AppxBundleManifest.xml"))
        identity(manifest.find("{*}Identity"), version)
        packages = manifest.findall("{*}Packages/{*}Package")
        require(len(packages) == 2 and {p.get("Architecture") for p in packages} == ARCHES,
                "The bundle must include exactly one x64 and one ARM64 application package")
        names = archive.namelist()
        require(len(names) == len(set(names)), "Bundle contains duplicate paths")
        for p in packages:
            arch = p.get("Architecture")
            name = p.get("FileName")
            require(p.get("Type") == "application" and p.get("Version") == version
                    and name == f"AlohaSocial-{version}-{arch}.msix", "Invalid bundle entry")
            with tempfile.TemporaryFile() as child, archive.open(name) as part:
                shutil.copyfileobj(part, child)
                child.seek(0)
                with zipfile.ZipFile(child) as package:
                    inner = ET.fromstring(package.read("AppxManifest.xml"))
                    i = inner.find("{*}Identity")
                    identity(i, version)
                    require(i.get("ProcessorArchitecture") == arch, "Inner package architecture mismatch")
                    families = inner.findall("{*}Dependencies/{*}TargetDeviceFamily")
                    require(len(families) == 1 and families[0].get("Name") == "Windows.Desktop",
                            "Non-desktop package in bundle")
                    require({"en-US", "de-DE"} == {r.get("Language") for r in
                            inner.findall("{*}Resources/{*}Resource")}, "Unexpected language resources")
                    require({"Assets/StoreLogo.png", "Assets/Square44x44Logo.png",
                             "Assets/Square150x150Logo.png"}.issubset(package.namelist()),
                            "Missing original-logo assets")
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def prepare(tag, output):
    version = version_from_tag(tag)
    sha = trusted_release(tag)
    run = locate_build(tag, sha)
    output.mkdir()
    gh("run", "download", run, "--repo", REPO, "--name", "microsoft-store-bundle",
       "--dir", str(output))
    files = list(output.iterdir())
    require(len(files) == 1 and files[0].is_file(), "Expected a single release bundle")
    digest = verify_bundle(files[0], version)
    require(trusted_release(tag) == sha, "Release changed during packaging")
    return {"tag": tag, "sha": sha, "build_run": run, "digest": digest}


def prior_submission(app):
    require(app.get("id") == STORE_ID and app.get("packageIdentityName") == IDENTITY
            and app.get("publisherName") == PUBLISHER and app.get("packageFamilyName") == FAMILY,
            "Partner Center product identity differs")
    require(not app.get("pendingApplicationSubmission"),
            "An existing submission needs attention in Partner Center; never delete it automatically")
    previous = (app.get("lastPublishedApplicationSubmission") or {}).get("id")
    require(isinstance(previous, str) and previous.isdigit(),
            "Complete the first Store publication manually before enabling this workflow")
    return previous


def package_versions(submission):
    packages = submission.get("applicationPackages") or []
    require(packages and all(p.get("fileStatus") == "Uploaded"
            and str(p.get("fileName", "")).lower().endswith((".msix", ".msixbundle"))
            and p.get("targetDeviceFamilies")
            and all(f.startswith("Windows.Desktop ") for f in p["targetDeviceFamilies"])
            for p in packages),
            "Existing packages are not exclusively desktop MSIX; manual review required")
    return [version_tuple(p.get("version")) for p in packages]


def update_payload(draft, filename, version):
    require(draft.get("status") == "PendingCommit", "New submission is not editable")
    previous = package_versions(draft)
    require(version_tuple(version) > max(previous), "New version must exceed existing packages")
    require(draft.get("listings") and draft.get("pricing") is not None,
            "Incomplete clone: do not overwrite existing listing or pricing")
    require(not (draft.get("packageDeliveryOptions") or {}).get("packageRollout", {})
                .get("isPackageRollout"), "There is a configured gradual rollout; review manually")
    # Keep every existing writable listing, price, privacy, accessibility and device choice.
    payload = copy.deepcopy(draft)
    for field in ("id", "status", "statusDetails", "fileUploadUrl", "friendlyName"):
        payload.pop(field, None)
    for p in payload["applicationPackages"]:
        p["fileStatus"] = "PendingDelete"
    payload["applicationPackages"].append({
        "fileName": filename, "fileStatus": "PendingUpload",
        "minimumDirectXVersion": "None", "minimumSystemRam": "None"})
    payload["targetPublishMode"] = "Immediate"
    return payload


def request(host, method, path, headers, body=None, timeout=60):
    # Use HTTPS without automatic redirects; never log tokens, SAS URLs or response bodies.
    conn = http.client.HTTPSConnection(host, timeout=timeout)
    try:
        conn.request(method, path, body=body, headers=headers)
        response = conn.getresponse()
        data = response.read()
        require(200 <= response.status < 300, f"{method} to {host} failed (HTTP {response.status})")
        return data
    except (OSError, http.client.HTTPException):
        raise ReleaseError(f"{method} to {host} failed; review Partner Center before retrying") from None
    finally:
        conn.close()


class Store:
    def __init__(self):
        tenant = os.environ.get("MS_STORE_TENANT_ID", "")
        client = os.environ.get("MS_STORE_CLIENT_ID", "")
        secret = os.environ.get("MS_STORE_CLIENT_SECRET", "")
        require(re.fullmatch(r"[0-9a-fA-F-]{36}", tenant) and
                re.fullmatch(r"[0-9a-fA-F-]{36}", client) and secret,
                "Configure the protected environment's Entra credentials")
        form = urllib.parse.urlencode({"grant_type": "client_credentials",
                                      "client_id": client, "client_secret": secret,
                                      "resource": "https://" + API})
        self.token = json.loads(request("login.microsoftonline.com", "POST",
                                f"/{tenant}/oauth2/token",
                                {"Content-Type": "application/x-www-form-urlencoded"}, form))["access_token"]

    def call(self, method, path, payload=None):
        data = request(API, method, path, {"Authorization": "Bearer " + self.token,
                                         "Content-Type": "application/json"},
                       json.dumps(payload) if payload is not None else None)
        return json.loads(data) if data else {}

    def upload(self, url, bundle):
        target = urllib.parse.urlsplit(url)
        require(target.scheme == "https" and target.hostname and
                re.fullmatch(r"[a-z0-9]+\.blob\.core\.windows\.net", target.hostname)
                and target.netloc == target.hostname and target.query and not target.fragment,
                "Unexpected Azure Blob upload URL")
        # Store API expects a ZIP with the named package at its root, not bare MSIX.
        with tempfile.TemporaryDirectory() as temp:
            zipped = Path(temp) / "submission.zip"
            with zipfile.ZipFile(zipped, "w", compression=zipfile.ZIP_STORED) as archive:
                archive.write(bundle, bundle.name)
            with zipped.open("rb") as stream:
                request(target.hostname, "PUT", target.path + "?" + target.query,
                        {"x-ms-blob-type": "BlockBlob", "x-ms-version": "2023-11-03",
                         "Content-Length": str(zipped.stat().st_size), "Content-Type": "application/zip"},
                        stream, timeout=600)


def submit(store, bundle, version):
    previous = prior_submission(store.call("GET", APP))
    published = store.call("GET", f"{APP}/submissions/{previous}")
    require(published.get("status") == "Published", "Last submission is not published")
    newest = max(package_versions(published))
    wanted = version_tuple(version)
    if wanted == newest:
        print("Store already has this version; no submission created")
        return
    require(wanted > newest, "Refusing to downgrade the Store")
    # Validate clone assumptions before modifying Partner Center.
    preview = copy.deepcopy(published)
    preview["status"] = "PendingCommit"
    update_payload(preview, bundle.name, version)
    draft = store.call("POST", APP + "/submissions")
    sid = draft.get("id")
    require(isinstance(sid, str) and sid.isdigit(), "Invalid submission identifier")
    print(f"Created submission {sid}; do not manually edit this API-owned draft")
    path = f"{APP}/submissions/{sid}"
    payload = update_payload(draft, bundle.name, version)
    # Re-check version/history and leave all existing listing metadata untouched.
    require(max(package_versions(draft)) == newest, "Published packages changed while creating draft")
    sas = draft.get("fileUploadUrl")
    require(isinstance(sas, str) and sas, "Missing upload URL")
    updated = store.call("PUT", path, payload)
    require(updated.get("id") == sid and updated.get("status") == "PendingCommit"
            and any(p.get("fileName") == bundle.name and p.get("fileStatus") == "PendingUpload"
                    for p in updated.get("applicationPackages", [])),
            "Store did not confirm the intended package update")
    store.upload(sas, bundle)
    store.call("POST", path + "/commit")
    # Poll ingestion rather than falsely reporting public availability.
    for _ in range(30):
        result = store.call("GET", path + "/status")
        status = result.get("status")
        if status in {"PreProcessing", "Certification", "PendingPublication",
                      "Publishing", "Published", "Release"}:
            print(f"Submission {sid}: {status}; Microsoft certification/publication is separate")
            return
        require(status == "CommitStarted", f"Submission {sid} not accepted; review Partner Center")
        time.sleep(10)
    raise ReleaseError(f"Submission {sid} commit status still pending; review Partner Center")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    p = sub.add_parser("prepare")
    p.add_argument("--tag", required=True)
    p.add_argument("--output", type=Path, required=True)
    p = sub.add_parser("verify")
    p.add_argument("--tag", required=True)
    p.add_argument("--bundle", type=Path, required=True)
    p = sub.add_parser("submit")
    p.add_argument("--tag", required=True)
    p.add_argument("--sha", required=True)
    p.add_argument("--digest", required=True)
    p.add_argument("--bundle", type=Path, required=True)
    args = parser.parse_args()
    version = version_from_tag(args.tag)
    if args.command == "prepare":
        result = prepare(args.tag, args.output)
        with open(os.environ["GITHUB_OUTPUT"], "a") as out:
            for k, v in result.items():
                print(f"{k}={v}", file=out)
        print(f"Verified package from build {result['build_run']}")
    elif args.command == "verify":
        print(verify_bundle(args.bundle, version))
    else:
        require(os.environ.get("MS_STORE_AUTO_PUBLISH") == "true",
                "Automatic submission is not enabled")
        require(trusted_release(args.tag) == args.sha, "Release commit changed")
        require(verify_bundle(args.bundle, version) == args.digest, "Bundle hash changed")
        submit(Store(), args.bundle, version)


if __name__ == "__main__":
    try:
        main()
    except (ReleaseError, KeyError, ValueError, zipfile.BadZipFile, ET.ParseError,
            subprocess.CalledProcessError) as exc:
        # Only messages generated by us are safe to log; library exceptions can contain URLs.
        print(f"::error::{exc if isinstance(exc, ReleaseError) else 'Invalid response, package or GitHub operation'}")
        raise SystemExit(1) from None

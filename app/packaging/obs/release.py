#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Prepare immutable native package sources; sync to OBS only on explicit approval."""

from __future__ import annotations

import argparse
import datetime as dt
import email.utils
import gzip
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess as sp
import sys
import tarfile
import tempfile
import urllib.request
import xml.etree.ElementTree as ET

PROJECT = "home:aloha-social"
PACKAGE = "aloha-social"
API = "https://api.opensuse.org"
UPSTREAM = "https://github.com/AlohaSocial/Desktop.git"
RELEASE_API = "https://api.github.com/repos/AlohaSocial/Desktop/releases/tags/"
MANIFEST = "aloha-release.json"
HERE = Path(__file__).resolve().parent
STABLE = r"(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)"
SHA = re.compile(r"[0-9a-f]{40}")
HASH = re.compile(r"[0-9a-f]{64}")


class ReleaseError(RuntimeError):
    pass


def require(condition: bool, message: str) -> None:
    if not condition:
        raise ReleaseError(message)


def command(args: list[str], cwd: Path, *, env=None, timeout=180, secrets=()) -> str:
    try:
        result = sp.run(args, cwd=cwd, env=env, stdin=sp.DEVNULL, capture_output=True,
                        encoding="utf-8", errors="replace", timeout=timeout, check=True)
    except sp.CalledProcessError as exc:
        detail = (exc.stderr + "\n" + exc.stdout).strip()[-3000:]
        for secret in secrets:
            if secret:
                detail = detail.replace(secret, "***")
        raise ReleaseError(f"{args[0]} failed ({exc.returncode}): {detail}") from None
    except (OSError, sp.TimeoutExpired) as exc:
        raise ReleaseError(f"{args[0]} unavailable or timed out: {type(exc).__name__}") from None
    detail = result.stdout.strip()
    for secret in secrets:
        if secret:
            detail = detail.replace(secret, "***")
    return detail


def clean_git_env() -> dict[str, str]:
    env = {k: v for k, v in os.environ.items() if not k.startswith("GIT_")}
    env.update(GIT_CONFIG_NOSYSTEM="1", GIT_CONFIG_GLOBAL=os.devnull, GIT_TERMINAL_PROMPT="0")
    return env


def git(repo: Path, *args: str) -> str:
    return command(["git", *args], repo, env=clean_git_env())


def version_tuple(version: str) -> tuple[int, ...]:
    require(bool(re.fullmatch(STABLE, version)), f"Invalid stable version: {version}")
    return tuple(map(int, version.split(".")))


def source_version(repo: Path, commit: str, tag: str | None) -> str:
    require(bool(SHA.fullmatch(commit)), "Use a full lower-case 40-character commit SHA")
    require(git(repo, "rev-parse", "--verify", f"{commit}^{{commit}}") == commit,
            "Commit does not identify a Git commit")
    if tag is not None:
        require(bool(re.fullmatch("v" + STABLE, tag)), "Only stable vX.Y.Z releases are eligible")
        require(git(repo, "rev-parse", "--verify", f"refs/tags/{tag}^{{commit}}") == commit,
                "Tag/commit mismatch")
    cmake = git(repo, "show", f"{commit}:CMakeLists.txt")
    matches = re.findall(r"^\s*VERSION (\d+\.\d+\.\d+)\s*$", cmake, re.MULTILINE)
    require(len(matches) == 1, "Cannot determine unique CMake project VERSION")
    version = matches[0]
    version_tuple(version)
    require(tag is None or tag == "v" + version, "Tag and project version disagree")
    metainfo = ET.fromstring(git(repo, "show", f"{commit}:app/packaging/linux/com.nextcloud.AlohaSocial.metainfo.xml"))
    appstream = metainfo.find("./releases/release")
    require(appstream is not None and appstream.get("version") == version,
            "CMake and latest AppStream release version disagree")
    require(not any(line.startswith("160000 ") for line in git(repo, "ls-tree", "-r", commit).splitlines()),
            "Submodules require explicit source packaging; refusing incomplete archive")
    return version


def digest(path: Path) -> str:
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def write_archive(repo: Path, commit: str, prefix: str, out: Path, paths: list[str]) -> None:
    # git archive records commit timestamps, modes and source contents independently
    # of the working directory. gzip's header has no current timestamp or filename.
    args = ["git", "archive", "--format=tar", f"--prefix={prefix}/", commit, "--", *paths]
    with tempfile.TemporaryFile() as raw:
        result = sp.run(args, cwd=repo, env=clean_git_env(), stdin=sp.DEVNULL,
                        stdout=raw, stderr=sp.PIPE, check=False, timeout=180)
        require(result.returncode == 0, f"Unable to archive exact commit: {result.stderr.decode(errors='replace')}")
        raw.seek(0)
        with out.open("wb") as compressed, gzip.GzipFile(filename="", mode="wb", fileobj=compressed,
                                                            mtime=0) as archive:
            shutil.copyfileobj(raw, archive)


def unpack(path: Path, into: Path) -> None:
    # Reject unsafe links or traversal in the source tar. Python >= 3.12.
    with tarfile.open(path, "r:gz") as archive:
        archive.extractall(into, filter="data")


def expected_filenames(version: str) -> set[str]:
    version_tuple(version)
    return {f"{PACKAGE}-{version}.tar.gz", f"{PACKAGE}_{version}.orig.tar.gz",
            f"{PACKAGE}_{version}-1.debian.tar.xz", f"{PACKAGE}_{version}-1.dsc",
            f"{PACKAGE}.spec", "_service"}


def change_debian_version(source: Path, version: str, epoch: int, env: dict[str, str]) -> None:
    changelog = source / "debian/changelog"
    current = command(["dpkg-parsechangelog", "-S", "Version"], source, env=env)
    require(bool(re.fullmatch(STABLE + r"-1", current)), "Debian template needs a stable version ending -1")
    target = version + "-1"
    if current == target:
        return
    require(version_tuple(current[:-2]) < version_tuple(version), "Debian template is newer than release tag")
    maintainer = command(["dpkg-parsechangelog", "-S", "Maintainer"], source, env=env)
    require(bool(re.fullmatch(r"[^\r\n<>]+ <[^\r\n<> ]+@[^\r\n<> ]+>", maintainer)),
            "Debian changelog maintainer is missing")
    date = email.utils.format_datetime(dt.datetime.fromtimestamp(epoch, dt.timezone.utc))
    old = changelog.read_text(encoding="utf-8")
    changelog.write_text(f"{PACKAGE} ({target}) unstable; urgency=medium\n\n"
                         f"  * Package the upstream v{version} release.\n\n"
                         f" -- {maintainer}  {date}\n\n{old}", encoding="utf-8")
    os.utime(changelog, (epoch, epoch))
    require(command(["dpkg-parsechangelog", "-S", "Version"], source, env=env) == target,
            "Generated Debian changelog version mismatch")


def update_spec(source: Path, output: Path, version: str) -> None:
    spec = source.read_text(encoding="utf-8")
    matches = re.findall(r"^Version:\s*(" + STABLE + r")\s*$", spec, re.MULTILINE)
    require(len(matches) == 1, "RPM spec must contain exactly one stable Version field")
    require(version_tuple(matches[0]) <= version_tuple(version), "RPM template is newer than release tag")
    spec = re.sub(r"^Version:[^\S\n]*" + STABLE + r"[^\S\n]*$", f"Version:        {version}", spec,
                  flags=re.MULTILINE)
    output.write_text(spec, encoding="utf-8")


def write_service(stage: Path, version: str) -> None:
    # OBS verifies uploaded source files after the commit. There is deliberately
    # no network-fetching service, so retries cannot fetch new bytes from main.
    services = []
    for name in sorted(expected_filenames(version) - {"_service"}):
        service = ET.Element("service", {"name": "verify_file"})
        for parameter, value in (("file", name), ("verifier", "sha256"), ("checksum", digest(stage / name))):
            ET.SubElement(service, "param", {"name": parameter}).text = value
        ET.indent(service, space="  ")
        services.append(ET.tostring(service, encoding="unicode"))
    template = (HERE / "_service.in").read_text(encoding="utf-8")
    require(template.count("@SERVICES@") == 1, "Invalid source service template")
    (stage / "_service").write_text(template.replace("@SERVICES@", "\n  ".join(services)), encoding="utf-8")
    ET.parse(stage / "_service")


def prepare(repo: Path, commit: str, tag: str | None, output: Path) -> None:
    version = source_version(repo, commit, tag)
    epoch = int(git(repo, "show", "-s", "--format=%ct", commit))
    env = {k: v for k, v in os.environ.items() if not k.startswith(("DEB_", "DPKG_"))}
    env.update(SOURCE_DATE_EPOCH=str(epoch), TZ="UTC", LC_ALL="C.UTF-8")
    require(not output.exists() and not output.is_symlink(), "Output must be a new directory")
    require(output.parent.is_dir(), "Output's parent directory must exist")
    with tempfile.TemporaryDirectory(prefix="aloha-native-source-", dir=output.parent) as tmp:
        work = Path(tmp)
        stage = work / "stage"
        stage.mkdir()
        prefix = f"{PACKAGE}-{version}"
        orig = stage / f"{PACKAGE}_{version}.orig.tar.gz"
        # Debian's pristine upstream archive excludes the debian directory.
        write_archive(repo, commit, prefix, orig, [".", ":(exclude)debian"])
        shutil.copyfile(orig, stage / f"{prefix}.tar.gz")
        # Both packages consume identical upstream bytes. Debian packaging is a
        # separate source archive; all of its files also come from the commit.
        unpack(orig, stage)
        source = stage / prefix
        debian_archive = work / "packaging.tar.gz"
        write_archive(repo, commit, prefix, debian_archive, ["debian"])
        unpack(debian_archive, stage)
        change_debian_version(source, version, epoch, env)
        update_spec(source / "app/packaging/rpm/aloha-social.spec", stage / f"{PACKAGE}.spec", version)
        print(command(["dpkg-source", "-Zxz", "-b", str(source)], stage, env=env))
        shutil.rmtree(source)  # Only the temporary extracted source tree.
        require(all((stage / name).is_file() for name in expected_filenames(version) - {"_service"}),
                "Debian source build did not produce the expected .dsc and .debian.tar.xz")
        write_service(stage, version)
        manifest = {"schema": 1, "version": version, "release_tag": tag, "commit": commit,
                    "source_date_epoch": epoch, "upstream": UPSTREAM,
                    "files": {name: digest(stage / name) for name in sorted(expected_filenames(version))}}
        (stage / MANIFEST).write_text(json.dumps(manifest, indent=2, sort_keys=True) + "\n", encoding="utf-8")
        validate_stage(stage)
        stage.rename(output)
    print(f"Prepared {output}: {version}, {commit}, {'release' if tag else 'CI-only snapshot'}")


def validate_stage(stage: Path, *, checkout=False) -> dict:
    require(stage.is_dir() and not stage.is_symlink(), "Source staging directory is missing or unsafe")
    manifest_path = stage / MANIFEST
    require(manifest_path.is_file() and not manifest_path.is_symlink(), "Source manifest missing or unsafe")
    try:
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
        require(manifest["schema"] == 1 and manifest["upstream"] == UPSTREAM, "Unexpected source manifest")
        version = manifest["version"]
        names = expected_filenames(version)
        require(bool(SHA.fullmatch(manifest["commit"])), "Invalid manifest commit")
        require(manifest["release_tag"] in (None, "v" + version), "Invalid manifest release tag")
        require(set(manifest["files"]) == names, "Manifest does not list exactly the managed sources")
        actual = {p.name for p in stage.iterdir()}
        allowed = names | {MANIFEST} | ({".osc"} if checkout else set())
        require(actual == allowed, f"Unexpected or missing staged files: {sorted(actual ^ allowed)}")
        for name, checksum in manifest["files"].items():
            path = stage / name
            require(path.is_file() and not path.is_symlink() and bool(HASH.fullmatch(checksum)),
                    f"Invalid staged file: {name}")
            require(digest(path) == checksum, f"Checksum mismatch: {name}")
        require(manifest["files"][f"{PACKAGE}-{version}.tar.gz"] ==
                manifest["files"][f"{PACKAGE}_{version}.orig.tar.gz"], "Source archives differ")
        services = ET.parse(stage / "_service").getroot()
        require(services.tag == "services", "Invalid source service")
        verified = {}
        for service in services:
            require(service.tag == "service" and service.attrib == {"name": "verify_file"},
                    "Unexpected source service")
            params = {p.attrib["name"]: p.text for p in service}
            require(len(service) == 3 and set(params) == {"file", "verifier", "checksum"}
                    and params["verifier"] == "sha256" and params["file"] not in verified,
                    "Invalid source service checksums")
            verified[params["file"]] = params["checksum"]
        require(verified == {n: h for n, h in manifest["files"].items() if n != "_service"},
                "Service checksums do not match release manifest")
        return manifest
    except (KeyError, ValueError, TypeError, ET.ParseError) as exc:
        raise ReleaseError("Invalid source manifest or source service XML") from exc


def check_public_release(tag: str, commit: str, cwd: Path) -> None:
    # Never trust a local/fork tag as an authorization to publish to upstream OBS.
    # Verify both the authoritative peeled tag and its published non-prerelease
    # release metadata; dry-runs never access either service.
    ref = f"refs/tags/{tag}"
    lines = git(cwd, "ls-remote", "--tags", UPSTREAM, ref, ref + "^{}")
    refs = dict(line.split("\t")[::-1] for line in lines.splitlines() if "\t" in line)
    require(refs.get(ref + "^{}", refs.get(ref)) == commit, "Official upstream tag does not resolve to commit")
    request = urllib.request.Request(RELEASE_API + tag, headers={"Accept": "application/vnd.github+json",
                                                               "User-Agent": "Aloha-native-packaging"})
    try:
        with urllib.request.urlopen(request, timeout=30) as response:
            release = json.load(response)
    except (OSError, ValueError) as exc:
        raise ReleaseError("Could not verify published upstream GitHub release") from exc
    require(release.get("tag_name") == tag and release.get("draft") is False
            and release.get("prerelease") is False and bool(release.get("published_at")),
            "GitHub release is not a published stable release")


def tested_targets(path: Path) -> set[tuple[str, str, tuple[tuple[str, str], ...]]]:
    try:
        entries = json.loads(path.read_text(encoding="utf-8"))
        require(isinstance(entries, list) and bool(entries), "Tested target list is empty")
        targets = set()
        for item in entries:
            require(set(item) == {"repository", "architecture", "paths"} and
                    bool(re.fullmatch(r"[A-Za-z0-9_.-]+", item["repository"])) and
                    item["architecture"] in ("x86_64", "aarch64") and
                    isinstance(item["paths"], list) and bool(item["paths"]), "Invalid tested target entry")
            paths = []
            for base in item["paths"]:
                require(set(base) == {"project", "repository"} and
                        bool(re.fullmatch(r"[A-Za-z0-9_.:-]+", base["project"])) and
                        bool(re.fullmatch(r"[A-Za-z0-9_.-]+", base["repository"])), "Invalid tested OBS path")
                paths.append((base["project"], base["repository"]))
            targets.add((item["repository"], item["architecture"], tuple(paths)))
        require(len(targets) == len(entries), "Duplicate tested target entry")
        return targets
    except (OSError, KeyError, TypeError, ValueError) as exc:
        raise ReleaseError("Invalid tested targets JSON") from exc


def verify_project_meta(xml: str, targets: set[tuple[str, str, tuple[tuple[str, str], ...]]]) -> None:
    project = ET.fromstring(xml)
    require(project.tag == "project" and project.get("name") == PROJECT, "OBS project metadata mismatch")
    configured = {(repo.attrib["name"], arch.text,
                   tuple((base.attrib["project"], base.attrib["repository"]) for base in repo.findall("path")))
                  for repo in project.findall("repository") for arch in repo.findall("arch")}
    require(bool(configured), "OBS project has no configured build targets")
    require(configured <= targets,
            f"Untested OBS repository/architecture targets: {sorted(configured - targets)}")
    # Strictly check all configured targets, even if an OBS build/publish flag
    # is disabled for one. Maintainers can remove or test that target first.
    print(f"Validated {len(configured)} configured OBS target(s) against successful CI targets")


def osc_config(path: Path, username: str, password: str) -> None:
    require(bool(re.fullmatch(r"[A-Za-z0-9_.-]+", username)) and bool(password.strip())
            and "\n" not in password and "\r" not in password and password == password.strip(),
            "Missing or invalid OBS credentials")
    data = (f"[general]\napiurl = {API}\n\n[{API}]\nuser = {username}\npass = {password}\n"
            "credentials_mgr_class = osc.credentials.PlaintextConfigFileCredentialsManager\n")
    fd = os.open(path, os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o600)
    with os.fdopen(fd, "w", encoding="utf-8") as file:
        file.write(data)


def verify_provenance(repo: Path, tag: str, commit: str, manifest: dict) -> None:
    # The manifest is not a signature. Reproduce the exact release sources on
    # the protected publishing runner so a rewritten manifest cannot bypass
    # source provenance or substitute arbitrary bytes.
    with tempfile.TemporaryDirectory(prefix="aloha-verify-release-") as temporary:
        reference = Path(temporary) / "reference"
        prepare(repo, commit, tag, reference)
        require(validate_stage(reference) == manifest,
                "Staged sources do not reproduce the exact release commit with this toolchain")


def sync(stage: Path, *, publish: bool, tag: str | None, commit: str | None,
         targets_path: Path | None, repo: Path | None = None) -> None:
    manifest = validate_stage(stage)
    if tag is not None:
        require(tag == manifest["release_tag"], "Requested tag differs from staged release")
    if commit is not None:
        require(commit == manifest["commit"], "Requested commit differs from staged release")
    print(f"OBS target: {API} / {PROJECT} / {PACKAGE}")
    print(f"Staged source: {manifest['version']}, {manifest['commit']}")
    if not publish:
        print("DRY RUN: all source hashes verified; no credential lookup, network access or upload.")
        return
    require(bool(tag) and bool(commit) and bool(manifest["release_tag"]) and targets_path is not None,
            "Publication requires an official release tag, exact commit and tested targets JSON")
    targets = tested_targets(targets_path)
    require(repo is not None, "A trusted checkout of the exact release tag is required to publish")
    verify_provenance(repo, tag, commit, manifest)
    username = os.environ.get("OBS_USERNAME", "")
    password = os.environ.get("OBS_PASSWORD", "")
    require(bool(username) and bool(password), "Set OBS_USERNAME and OBS_PASSWORD in the protected release job")
    check_public_release(tag, commit, stage)
    with tempfile.TemporaryDirectory(prefix="aloha-obs-") as temporary:
        work = Path(temporary)
        config = work / "oscrc"
        osc_config(config, username, password)
        env = {k: v for k, v in os.environ.items() if not k.startswith(("OBS_", "OSC_"))}
        env.update(HOME=str(work), XDG_CONFIG_HOME=str(work / ".config"))

        def osc(*args: str, cwd: Path = work, timeout: int = 180) -> str:
            return command(["osc", "--config", str(config), "-A", API, *args], cwd,
                           env=env, timeout=timeout, secrets=(password,))

        verify_project_meta(osc("meta", "prj", PROJECT), targets)
        osc("checkout", PROJECT, PACKAGE)
        checkout = work / PROJECT / PACKAGE
        require(checkout.is_dir() and not checkout.is_symlink() and
                (checkout / ".osc").is_dir() and not (checkout / ".osc").is_symlink(),
                "Could not identify the expected isolated OBS checkout")
        require(not osc("status", cwd=checkout), "OBS checkout is not clean")
        existing = {p.name for p in checkout.iterdir()} - {".osc"}
        if existing:
            # Never silently replace manually-maintained OBS sources, links,
            # project services or other unknown configuration. Only our previously
            # validated manifest may authorize removal of obsolete managed files.
            previous = validate_stage(checkout, checkout=True)
            require(previous["release_tag"] is not None, "Existing OBS package is not a managed official release")
            if previous == manifest:
                print("OBS already has this identical release; nothing uploaded.")
                return
            require(version_tuple(previous["version"]) < version_tuple(manifest["version"]),
                    "Refusing to overwrite an existing version or publish a downgrade")
            for name in existing - (set(manifest["files"]) | {MANIFEST}):
                (checkout / name).unlink()
        for name in sorted(set(manifest["files"]) | {MANIFEST}):
            shutil.copyfile(stage / name, checkout / name)
        require(validate_stage(checkout, checkout=True) == manifest, "Checkout source verification failed")
        # Run the authenticated project-target check again immediately before
        # the only mutation, to reduce configuration drift during copying.
        verify_project_meta(osc("meta", "prj", PROJECT), targets)
        osc("addremove", cwd=checkout)
        if osc("status", cwd=checkout):
            print(osc("commit", "--noservice", "-m", f"Aloha Social {tag} ({commit})", cwd=checkout, timeout=600))
            print("Source committed to OBS; build results and publication must still be checked in OBS.")
        else:
            print("No OBS source changes; nothing uploaded.")


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="action", required=True)
    prep = sub.add_parser("prepare", help="Build exact-commit sources locally (no network)")
    prep.add_argument("--repo", type=Path, default=HERE.parents[2])
    prep.add_argument("--tag", help="Stable release tag; omit for non-publishable CI snapshot")
    prep.add_argument("--commit", required=True)
    prep.add_argument("--output", type=Path, required=True)
    upload = sub.add_parser("sync", help="Validate source stage; default dry-run, never writes to OBS")
    upload.add_argument("--source", type=Path, required=True)
    upload.add_argument("--repo", type=Path, default=HERE.parents[2],
                        help="Exact release checkout for independent source reproduction on publish")
    upload.add_argument("--tag")
    upload.add_argument("--commit")
    upload.add_argument("--tested-targets", type=Path)
    upload.add_argument("--publish", action="store_true", help="Commit to the existing approved OBS package")
    options = parser.parse_args(argv)
    try:
        if options.action == "prepare":
            prepare(options.repo.resolve(), options.commit, options.tag, options.output.absolute())
        else:
            sync(options.source.resolve(), publish=options.publish, tag=options.tag,
                 commit=options.commit, targets_path=options.tested_targets, repo=options.repo.resolve())
    except (ReleaseError, OSError, sp.TimeoutExpired, tarfile.TarError, ET.ParseError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())

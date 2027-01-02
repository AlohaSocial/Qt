#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Gate release uploads on every native build and fresh installation test."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil

TARGETS = ('debian13','ubuntu2604','fedora44','tumbleweed','leap16')
ARCHES = ('amd64','arm64')
CHECKS = ['install','start','reinstall','restart','uninstall','profile-preserved']


def require(condition, message):
    if not condition:
        raise ValueError(message)


def digest(path):
    with path.open('rb') as binary:
        return hashlib.file_digest(binary, 'sha256').hexdigest()


def collect(root, version, commit):
    results = {}
    for target in TARGETS:
        for arch in ARCHES:
            folder = root / f'native-linux-{target}-{arch}'
            record = json.loads((folder / 'tested.json').read_text())
            require((record['target'], record['architecture'], record['version'], record['commit']) == (target, arch, version, commit), f'Wrong test identity: {folder}')
            require(record['checks'] == CHECKS, f'Incomplete install tests: {folder}')
            name = record['filename']
            require(Path(name).name == name and name.startswith('aloha-social'), f'Unsafe package name: {name}')
            package = folder / name
            suffix = '.deb' if target.startswith(('debian','ubuntu')) else '.rpm'
            require(package.suffix == suffix and package.is_file() and not package.is_symlink(), f'Missing package: {package}')
            require(digest(package) == record['sha256'], f'Package digest mismatch: {package}')
            results[(target,arch)] = package
    return results


def map_obs(results, mapping):
    """The protected maintainer mapping must match successful jobs, never guesses."""
    require(isinstance(mapping,list) and mapping, 'OBS_TARGETS_JSON must be a nonempty array')
    output = []
    seen = set()
    for entry in mapping:
        require(set(entry) == {'target','architecture','repository','paths'}, 'Unexpected OBS target fields')
        architecture = entry['architecture']
        native_arch = {'x86_64':'amd64','aarch64':'arm64'}.get(architecture)
        require((entry['target'],native_arch) in results, f'Untested OBS target: {entry}')
        require((entry['repository'],architecture) not in seen, 'Duplicate OBS target')
        seen.add((entry['repository'],architecture))
        require(entry['repository'] and isinstance(entry['paths'],list) and entry['paths'], 'Missing authenticated OBS repository path')
        output.append({k:entry[k] for k in ('repository','architecture','paths')})
    return output


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--artifacts',type=Path,required=True)
    p.add_argument('--version',required=True)
    p.add_argument('--commit',required=True)
    p.add_argument('--output',type=Path)
    p.add_argument('--obs-mapping',type=Path)
    p.add_argument('--obs-output',type=Path)
    a=p.parse_args()
    results=collect(a.artifacts,a.version,a.commit)
    require(len(results)==10, "Expected all ten native build results")
    if a.output:
        a.output.mkdir()
        for (target,arch),package in sorted(results.items()):
            shutil.copyfile(package,a.output/f'{target}-{arch}-{package.name}')
        with (a.output/'native-linux-SHA256SUMS').open('w') as f:
            for package in sorted(a.output.iterdir()):
                if package.name != 'native-linux-SHA256SUMS':
                    with package.open('rb') as binary:
                        f.write(f'{hashlib.file_digest(binary,"sha256").hexdigest()}  {package.name}\n')
    if a.obs_mapping:
        require(a.obs_output and not a.obs_output.exists(), 'Choose a new OBS output path')
        mapping=map_obs(results,json.loads(a.obs_mapping.read_text()))
        a.obs_output.write_text(json.dumps(mapping,indent=2,sort_keys=True)+'\n')
    print(f'Verified {len(results)} native packages and successful installation evidence.')


if __name__=='__main__':
    main()

#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
import hashlib
import importlib.util
import json
import os
import shutil
from pathlib import Path
import subprocess
import tempfile
import unittest

spec=importlib.util.spec_from_file_location('collect_release',Path(__file__).with_name('collect-release.py'))
module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)


class ReleaseGateTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory();self.root=Path(self.temp.name)
        self.addCleanup(self.temp.cleanup)
        self.version='1.0.0';self.commit='0'*40
        for target in module.TARGETS:
            for arch in module.ARCHES:
                folder=self.root/f'native-linux-{target}-{arch}';folder.mkdir()
                suffix='deb' if target.startswith(('debian','ubuntu')) else 'rpm'
                package=folder/f'aloha-social-{self.version}.{suffix}';package.write_bytes(f'{target}/{arch}'.encode())
                record={'target':target,'architecture':arch,'version':self.version,'commit':self.commit,'filename':package.name,'sha256':hashlib.sha256(package.read_bytes()).hexdigest(),'checks':module.CHECKS}
                (folder/'tested.json').write_text(json.dumps(record))

    def collect(self):
        return module.collect(self.root,self.version,self.commit)

    def test_requires_all_ten_packets(self):
        self.assertEqual(len(self.collect()),10)
        (self.root/'native-linux-leap16-arm64'/'tested.json').unlink()
        with self.assertRaises(FileNotFoundError): self.collect()

    def test_bad_sha_fails(self):
        package=self.collect()[('debian13','amd64')];package.write_bytes(b'wrong')
        with self.assertRaises(ValueError): self.collect()

    def test_missing_install_check_fails(self):
        p=self.root/'native-linux-fedora44-amd64'/'tested.json'
        record=json.loads(p.read_text());record['checks'].pop();p.write_text(json.dumps(record))
        with self.assertRaises(ValueError): self.collect()

    def test_obs_mapping_uses_only_successful_native_jobs(self):
        results=self.collect()
        entry={'target':'debian13','architecture':'x86_64','repository':'example','paths':[{'project':'example:base','repository':'standard'}]}
        self.assertEqual(module.map_obs(results,[entry]),[{k:v for k,v in entry.items() if k!='target'}])
        with self.assertRaises(ValueError): module.map_obs(results,[{**entry,'target':'unverified'}])
        with self.assertRaises(ValueError): module.map_obs(results,[entry,entry])

class LocalSuseRpmTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.package = self.root / 'aloha-social-1.0.0-1.x86_64.rpm'
        self.package.write_bytes(b'local build artifact')
        self.checksum = self.root / 'built-rpm.sha256'
        self.checksum.write_text(hashlib.sha256(self.package.read_bytes()).hexdigest() + '\n')
        self.log = self.root / 'zypper-arguments'
        # Record the exact package manager invocation without installing
        # anything on the development machine.
        zypper = self.root / 'zypper'
        zypper.write_text('#!/bin/bash\nprintf "%s\\n" "$@" > "$TEST_ZYPPER_LOG"\n')
        zypper.chmod(0o755)
        # Do not let the development host hide a missing runtime utility.
        # The minimal-image gate must use only Bash builtins, sha256sum and
        # the Zypper entry point; no cmp, diffutils or other shell commands.
        (self.root / 'sha256sum').symlink_to(shutil.which('sha256sum'))
        self.env = {**os.environ, 'PATH': str(self.root),
                    'TEST_ZYPPER_LOG': str(self.log)}
        self.installer = Path(__file__).with_name('install-local-suse-rpm.sh')

    def attempt(self, mode='install', package=None):
        return subprocess.run([self.installer, mode, package or self.package, self.checksum],
                              env=self.env, capture_output=True, text=True)

    def test_scoped_local_install_and_reinstall(self):
        for mode, flags in [('install', []), ('reinstall', ['--force'])]:
            result = self.attempt(mode)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(self.log.read_text().splitlines(),
                             ['-n', 'install', '--no-recommends', '--allow-unsigned-rpm',
                              *flags, str(self.package)])

    def test_tampering_blocks_install_and_reinstall(self):
        self.package.write_bytes(b'changed build artifact')
        for mode in ('install', 'reinstall'):
            self.assertNotEqual(self.attempt(mode).returncode, 0)
            self.assertFalse(self.log.exists())

    def test_missing_or_malformed_digest_blocks_install(self):
        digest = self.checksum.read_text()
        self.checksum.unlink()
        self.assertNotEqual(self.attempt().returncode, 0)
        self.checksum.write_text('')
        self.assertNotEqual(self.attempt().returncode, 0)
        self.checksum.write_text(digest + digest)
        self.assertNotEqual(self.attempt().returncode, 0)
        self.checksum.write_text(digest + '\n')
        self.assertNotEqual(self.attempt().returncode, 0)
        self.checksum.write_text(digest.rstrip('\n'))
        self.assertNotEqual(self.attempt().returncode, 0)
        # Bash string input can silently discard NUL; exact byte-level
        # integrity checks must reject even invisible extra bytes.
        self.checksum.write_bytes(digest.encode() + b'\x00')
        self.assertNotEqual(self.attempt().returncode, 0)
        self.checksum.write_bytes(digest.encode()[:20] + b'\x00' + digest.encode()[20:])
        self.assertNotEqual(self.attempt().returncode, 0)
        self.assertFalse(self.log.exists())

    def test_symlink_and_invalid_mode_never_invoke_zypper(self):
        symlink = self.root / 'aloha-social-other.rpm'
        symlink.symlink_to(self.package)
        self.assertNotEqual(self.attempt(package=symlink).returncode, 0)
        self.assertNotEqual(self.attempt('remove').returncode, 0)
        self.assertFalse(self.log.exists())

if __name__=='__main__':unittest.main()

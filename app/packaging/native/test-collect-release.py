#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
import hashlib
import importlib.util
import json
from pathlib import Path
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

if __name__=='__main__':unittest.main()

# SPDX-License-Identifier: GPL-3.0-or-later
"""Synthetic tests of the exact manifest template and architecture verifier."""
import hashlib
import importlib.util
from pathlib import Path
import struct
import tempfile
import unittest
import zipfile

HERE = Path(__file__).parent
spec = importlib.util.spec_from_file_location("verify_store", HERE / "verify-store-package.py")
verifier = importlib.util.module_from_spec(spec)
spec.loader.exec_module(verifier)


class StorePackageTests(unittest.TestCase):
    def make_payload(self, architecture):
        version = "1.2.3.0"
        manifest = (HERE / "AppxManifest.xml.in").read_text().replace(
            "@VERSION@", version).replace("@ARCH@", architecture)
        pe = bytearray(128)
        pe[:2] = b"MZ"
        struct.pack_into("<I", pe, 60, 64)
        pe[64:68] = b"PE\0\0"
        struct.pack_into("<H", pe, 68, {"x64": 0x8664, "arm64": 0xAA64}[architecture])
        files = {"AppxManifest.xml": manifest, "qt.conf": "[Paths]",
                 "LICENSES/GPL-3.0-or-later.txt": "GPL",
                 "LICENSES/THIRD-PARTY-SOURCES.txt": "sources",
                 "AppxBlockMap.xml": "<BlockMap/>"}
        for file in ("alohasocial.exe", "Qt6Core.dll", "libmpv-2.dll",
                     f"libcrypto-3-{architecture}.dll"):
            files[file] = pe
        for stem, size in verifier.ASSETS.items():
            files[f"Assets/{stem}.png"] = (b"\x89PNG\r\n\x1a\n" + b"\0\0\0\rIHDR" +
                                           struct.pack(">II", size, size))
        return files

    def check(self, files, architecture):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "fixture.msix"
            with zipfile.ZipFile(path, "w") as archive:
                for name, body in files.items():
                    archive.writestr(name, body)
            verifier.verify(path, architecture, "1.2.3.0")

    def test_publisher_matches_assigned_package_family(self):
        # Windows derives the 13-character publisher ID from the first eight
        # bytes of SHA-256 over the UTF-16LE publisher string (custom base32).
        digest = hashlib.sha256(verifier.PUBLISHER.encode("utf-16le")).digest()[:8]
        bits = "".join(f"{byte:08b}" for byte in digest) + "0"
        alphabet = "0123456789abcdefghjkmnpqrstvwxyz"
        publisher_id = "".join(alphabet[int(bits[i:i+5], 2)] for i in range(0, 65, 5))
        self.assertEqual(f"{verifier.NAME}_{publisher_id}", "AlohaSocial.AlohaSocial_prdjeeytabjvg")

    def test_native_architectures(self):
        for architecture in ("x64", "arm64"):
            with self.subTest(architecture=architecture):
                self.check(self.make_payload(architecture), architecture)

    def test_reject_wrong_identity(self):
        for field in ("AlohaSocial.AlohaSocial", verifier.PUBLISHER, "1.2.3.0"):
            with self.subTest(field=field):
                files = self.make_payload("arm64")
                files["AppxManifest.xml"] = files["AppxManifest.xml"].replace(field, "different")
                with self.assertRaisesRegex(ValueError, "Incorrect identity"):
                    self.check(files, "arm64")

    def test_reject_wrong_pe_architecture(self):
        files = self.make_payload("arm64")
        files["Qt6Core.dll"] = self.make_payload("x64")["Qt6Core.dll"]
        with self.assertRaisesRegex(ValueError, "Wrong architecture"):
            self.check(files, "arm64")

    def test_reject_wrong_logo_size(self):
        files = self.make_payload("x64")
        files["Assets/StoreLogo.png"] = files["Assets/Square44x44Logo.png"]
        with self.assertRaisesRegex(ValueError, "Invalid StoreLogo"):
            self.check(files, "x64")

    def test_reject_missing_license(self):
        files = self.make_payload("x64")
        del files["LICENSES/GPL-3.0-or-later.txt"]
        with self.assertRaisesRegex(ValueError, "Missing GPL"):
            self.check(files, "x64")

    def test_reject_signed_artifact(self):
        files = self.make_payload("x64")
        files["AppxSignature.p7x"] = b"test"
        with self.assertRaisesRegex(ValueError, "Expected an unsigned"):
            self.check(files, "x64")


if __name__ == "__main__":
    unittest.main()

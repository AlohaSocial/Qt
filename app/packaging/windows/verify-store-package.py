# SPDX-License-Identifier: GPL-3.0-or-later
"""Validate the actual Store package payload, not only the manifest template."""
import argparse
from pathlib import Path
import struct
import xml.etree.ElementTree as ET
import zipfile

NS = {"m": "http://schemas.microsoft.com/appx/manifest/foundation/windows10",
      "u": "http://schemas.microsoft.com/appx/manifest/uap/windows10",
      "r": "http://schemas.microsoft.com/appx/manifest/foundation/windows10/restrictedcapabilities"}
NAME = "AlohaSocial.AlohaSocial"
PUBLISHER = "CN=4CD82F92-1419-4A18-A236-A2052AAB5AFB"
ASSETS = {"StoreLogo": 50, "Square44x44Logo": 44, "Square150x150Logo": 150}


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def verify(package, architecture, version):
    with zipfile.ZipFile(package) as archive:
        manifest = ET.fromstring(archive.read("AppxManifest.xml"))
        identity = manifest.find("m:Identity", NS)
        require(identity is not None, "Missing identity")
        expected = {"Name": NAME, "Publisher": PUBLISHER,
                    "Version": version, "ProcessorArchitecture": architecture}
        require(all(identity.get(key) == value for key, value in expected.items()), "Incorrect identity")
        require(manifest.findtext("m:Properties/m:PublisherDisplayName", namespaces=NS) ==
                "Aloha Social", "Incorrect publisher display name")
        app = manifest.find("m:Applications/m:Application", NS)
        require(app is not None and app.get("Id") == "App" and
                app.get("EntryPoint") == "Windows.FullTrustApplication" and
                app.get("Executable") == "alohasocial.exe", "Incorrect executable activation")
        require(manifest.find("m:Capabilities/r:Capability[@Name='runFullTrust']", NS) is not None,
                "Missing desktop full-trust capability")
        protocol = app.find("m:Extensions/u:Extension/u:Protocol", NS)
        require(protocol is not None and protocol.get("Name") == "alohasocial",
                "Missing protocol activation")
        for stem, size in ASSETS.items():
            png = archive.read(f"Assets/{stem}.png")
            require(png[:8] == b"\x89PNG\r\n\x1a\n" and png[12:16] == b"IHDR" and
                    struct.unpack(">II", png[16:24]) == (size, size), f"Invalid {stem}")
        for filename in ("alohasocial.exe", "Qt6Core.dll", "libmpv-2.dll",
                         f"libcrypto-3-{architecture}.dll"):
            pe = archive.read(filename)
            offset, = struct.unpack_from("<I", pe, 60)
            require(pe[:2] == b"MZ" and pe[offset:offset+4] == b"PE\0\0" and
                    struct.unpack_from("<H", pe, offset+4)[0] ==
                    {"x64": 0x8664, "arm64": 0xAA64}[architecture], f"Wrong architecture: {filename}")
        require("qt.conf" in archive.namelist(), "Missing Qt runtime configuration")
        require("LICENSES/GPL-3.0-or-later.txt" in archive.namelist(), "Missing GPL license")
        require("LICENSES/THIRD-PARTY-SOURCES.txt" in archive.namelist(), "Missing source notices")
        require("AppxBlockMap.xml" in archive.namelist(), "Missing package block map")
        require("AppxSignature.p7x" not in archive.namelist(), "Expected an unsigned Store package")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("package", type=Path)
    parser.add_argument("--arch", choices=("x64", "arm64"), required=True)
    parser.add_argument("--version", required=True, help="Four-component Store version")
    args = parser.parse_args()
    verify(args.package, args.arch, args.version)
    print(f"Verified {args.arch} package {args.version}: {args.package}")


if __name__ == "__main__":
    main()

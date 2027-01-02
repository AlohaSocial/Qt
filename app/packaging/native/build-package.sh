#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Runs only inside a disposable, native-architecture distribution container.
set -euo pipefail
family=${1:?family required}
version=${2:?version required}
arch=${3:?architecture required}
[[ $version =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]
case "$arch" in amd64) machine=x86_64;; arm64) machine=aarch64;; *) exit 2;; esac
test "$(uname -m)" = "$machine"
export DEBIAN_FRONTEND=noninteractive
case "$family" in
  deb)
    apt-get update
    apt-get install -y --no-install-recommends dpkg-dev devscripts equivs python3 passwd util-linux ca-certificates
    ;;
  fedora)
    dnf -y install rpm-build dnf-plugins-core python3 shadow-utils util-linux ca-certificates
    ;;
  suse)
    zypper -n refresh
    zypper -n install --no-recommends rpm-build python3 shadow util-linux ca-certificates
    ;;
  *) echo "Unknown package family: $family" >&2; exit 2;;
esac
# The source is from the exact checked-out Git commit, not a mutable branch.
python3 /repo/app/packaging/obs/release.py sync --source /sources
export SOURCE_DATE_EPOCH=$(python3 -c 'import json;print(json.load(open("/sources/aloha-release.json"))["source_date_epoch"])')
useradd --create-home --shell /bin/bash packager
mkdir -p /work /out
case "$family" in
  deb)
    dpkg-source -x "/sources/aloha-social_${version}-1.dsc" /work/source
    cd /work/source
    mk-build-deps -i -r -t 'apt-get -y --no-install-recommends' debian/control
    chown -R packager:packager /work
    runuser -u packager -- env SOURCE_DATE_EPOCH="$SOURCE_DATE_EPOCH" DEB_BUILD_OPTIONS=parallel=2 dpkg-buildpackage -us -uc -b
    package="/work/aloha-social_${version}-1_${arch}.deb"
    test -s "$package"
    test "$(dpkg-deb -f "$package" Architecture)" = "$arch"
    test "$(dpkg-deb -f "$package" Version)" = "$version-1"
    dpkg-deb -I "$package" > /out/package-metadata.txt
    dpkg-deb -c "$package" > /out/package-files.txt
    cp "$package" /out/
    ;;
  *)
    top=/work/rpmbuild
    mkdir -p "$top"/{SOURCES,SPECS,BUILD,BUILDROOT,RPMS,SRPMS}
    cp "/sources/aloha-social-$version.tar.gz" "$top/SOURCES/"
    cp /sources/aloha-social.spec "$top/SPECS/"
    spec="$top/SPECS/aloha-social.spec"
    if [[ $family == fedora ]]; then
      dnf -y builddep "$spec"
    else
      test "$(rpm --eval '%{?suse_version}')" != ''
      # Keep each versioned dependency/pre-existing virtual provider intact.
      rpmspec -q --buildrequires "$spec" > /work/buildrequires.txt
      mapfile -t dependencies < /work/buildrequires.txt
      test "${#dependencies[@]}" -gt 0
      zypper -n install --no-recommends "${dependencies[@]}"
    fi
    chown -R packager:packager /work
    runuser -u packager -- env SOURCE_DATE_EPOCH="$SOURCE_DATE_EPOCH" rpmbuild -ba --define "_topdir $top" --define '_smp_mflags -j2' "$spec"
    shopt -s nullglob
    candidates=("$top/RPMS/$machine/aloha-social-$version-"*".$machine.rpm")
    test "${#candidates[@]}" -eq 1
    package=${candidates[0]}
    test "$(rpm -qp --qf '%{ARCH}' "$package")" = "$machine"
    test "$(rpm -qp --qf '%{VERSION}' "$package")" = "$version"
    rpm -qpi "$package" > /out/package-metadata.txt
    rpm -qpl "$package" > /out/package-files.txt
    cp "$package" /out/
    # Bind the unsigned local openSUSE RPM to the exact build output. The
    # fresh-runtime job validates this digest before each explicit local install.
    if [[ $family == suse ]]; then
      sha256sum -- "/out/${package##*/}" | cut -d' ' -f1 > /out/built-rpm.sha256
    fi
    ;;
esac
chmod -R a+rX /out

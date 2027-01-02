#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Fresh runtime container: no compiler/Qt SDK from the build environment.
set -euo pipefail
family=${1:?family required}
version=${2:?version required}
arch=${3:?architecture required}
target=${4:?target required}
commit=${5:?commit required}
case "$arch" in amd64) machine=x86_64;; arm64) machine=aarch64;; *) exit 2;; esac
test "$(uname -m)" = "$machine"
export DEBIAN_FRONTEND=noninteractive
shopt -s nullglob
case "$family" in
  deb)
    packages=(/out/aloha-social_*.deb)
    test "${#packages[@]}" -eq 1
    package=${packages[0]}
    apt-get update
    # Ubuntu's container excludes most /usr/share/doc files by default.
    # Install every shipped Aloha document so dpkg can verify the full
    # package without ignoring missing files or weakening its checks.
    deb_install_options=(-y --no-install-recommends
      -o 'Dpkg::Options::=--path-include=/usr/share/doc/aloha-social/*')
    apt-get install "${deb_install_options[@]}" "$package"
    apt-get install -y --no-install-recommends appstream desktop-file-utils python3 xvfb xauth dbus-daemon fonts-dejavu-core libgl1-mesa-dri libglx-mesa0 passwd util-linux
    test "$(dpkg-query -W -f='${Version}' aloha-social)" = "$version-1"
    ;;
  fedora)
    packages=(/out/aloha-social-*.rpm)
    test "${#packages[@]}" -eq 1
    package=${packages[0]}
    dnf -y --setopt=install_weak_deps=False install "$package"
    dnf -y install python3 xorg-x11-server-Xvfb xauth mesa-dri-drivers dbus-daemon shadow-utils util-linux
    ;;
  suse)
    packages=(/out/aloha-social-*.rpm)
    test "${#packages[@]}" -eq 1
    package=${packages[0]}
    zypper -n refresh
    /repo/app/packaging/native/install-local-suse-rpm.sh install "$package" /out/built-rpm.sha256
    zypper -n install --no-recommends python3 xorg-x11-server xvfb-run xauth Mesa-dri dbus-1-daemon shadow util-linux
    ;;
  *) exit 2;;
esac
# The app is a normal desktop user, never root. The test only uses synthetic
# data; no real service, credential, or user's files are accessed.
useradd --create-home --shell /bin/bash smoker
mkdir -p /out/evidence /home/smoker/.config/Nextcloud
printf 'keep this test profile\n' > /home/smoker/.config/Nextcloud/native-package-sentinel
chown -R smoker:smoker /out/evidence /home/smoker
verify_deb_package() {
  local report=$1 doc
  echo "Verifying all installed Debian package files"
  dpkg --verify aloha-social | tee "$report"
  if [[ -s $report ]]; then
    echo "Installed package integrity verification failed" >&2
    return 1
  fi
  # dh_compress decides whether each documentation file is compressed.
  for doc in README.md ACKNOWLEDGEMENTS.md; do
    if [[ ! -s /usr/share/doc/aloha-social/$doc && ! -s /usr/share/doc/aloha-social/$doc.gz ]]; then
      echo "Missing installed documentation: $doc" >&2
      return 1
    fi
  done
}
if [[ $family == deb ]]; then
  runuser -u smoker -- /repo/debian/tests/installed-smoke
  verify_deb_package /out/evidence/package-verify.txt
  apt-get install "${deb_install_options[@]}" --reinstall "$package"
else
  runuser -u smoker -- /repo/app/packaging/rpm/smoke-installed.sh "$version" /out/evidence
  if [[ $family == fedora ]]; then
    rpm -U --replacepkgs "$package"
  else
    /repo/app/packaging/native/install-local-suse-rpm.sh reinstall "$package" /out/built-rpm.sha256
  fi
fi
# Same-version reinstall verifies preservation of user data; it is not an
# upgrade from a previous release (no earlier native package exists yet).
grep -Fx 'keep this test profile' /home/smoker/.config/Nextcloud/native-package-sentinel
if [[ $family == deb ]]; then
  runuser -u smoker -- /repo/debian/tests/installed-smoke
  verify_deb_package /out/evidence/package-reinstall-verify.txt
  apt-get purge -y aloha-social
elif [[ $family == fedora ]]; then
  runuser -u smoker -- /repo/app/packaging/rpm/smoke-installed.sh "$version" /out/evidence/reinstalled
  dnf -y remove --noautoremove aloha-social
else
  runuser -u smoker -- /repo/app/packaging/rpm/smoke-installed.sh "$version" /out/evidence/reinstalled
  zypper -n remove aloha-social
fi
test ! -e /usr/bin/alohasocial
grep -Fx 'keep this test profile' /home/smoker/.config/Nextcloud/native-package-sentinel
# A successful evidence record is written only after install, start,
# reinstall, second start, uninstall and profile-preservation checks.
python3 - "$package" "$target" "$arch" "$version" "$commit" <<'PY'
import hashlib,json, pathlib, sys
package,target,arch,version,commit=sys.argv[1:]
p=pathlib.Path(package)
record={'target':target,'architecture':arch,'version':version,'commit':commit,
        'filename':p.name,'sha256':hashlib.sha256(p.read_bytes()).hexdigest(),
        'checks':['install','start','reinstall','restart','uninstall','profile-preserved']}
pathlib.Path('/out/tested.json').write_text(json.dumps(record,sort_keys=True)+'\n')
PY
chmod -R a+rX /out

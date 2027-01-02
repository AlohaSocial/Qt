#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# A build- and test-container handoff, never a production repository command.
set -euo pipefail
mode=${1:?mode required}
package=${2:?RPM required}
checksum=${3:?build digest required}
test "$#" -eq 3
case "$mode" in
  install) set --;;
  reinstall) set -- --force;;
  *) exit 2;;
esac
if [[ "$package" != /* || "${package##*/}" != aloha-social-*.rpm || ! -f "$package" || -L "$package" || ! -f "$checksum" || -L "$checksum" ]]; then
  echo 'Expected a regular local RPM and checksum record' >&2
  exit 1
fi
actual=$(sha256sum -- "$package")
# Compare hashes of the complete canonical digest record, including the
# single terminating newline. This needs only sha256sum (which already read
# the RPM); minimal Leap/Tumbleweed runtime images do not contain diffutils.
# Never interpret externally supplied paths or accept extra checksum bytes.
expected_record=$(printf '%s\n' "${actual%% *}" | sha256sum)
actual_record=$(sha256sum -- "$checksum")
if [[ ${actual_record%% *} != "${expected_record%% *}" ]]; then
  echo 'Local RPM changed since the build container produced it' >&2
  exit 1
fi
# Only this freshly built, checksum-verified local RPM is unsigned. Zypper's
# local-file flag leaves signature checks for all repository packages enabled.
exec zypper -n install --no-recommends --allow-unsigned-rpm "$@" "$package"

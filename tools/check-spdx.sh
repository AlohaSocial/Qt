#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# 12 §6 — every source file names its licence in its first lines.
set -eu
cd "$(dirname "$0")/.."
missing=0
for f in $(git ls-files '*.cpp' '*.h' '*.mm' '*.qml' '*.js' '*.frag' '*.cmake' '*.in' \
        '*.txt' '*.py' '*.sh' '*.ps1' '*.yml' '*.yaml' '*.iss' '*.xml' ':!LICENSES'); do
    if ! head -n 5 "$f" | grep -q 'SPDX-License-Identifier'; then
        echo "$f: no SPDX-License-Identifier line"
        missing=1
    fi
done
exit $missing

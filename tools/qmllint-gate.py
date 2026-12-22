#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""12 §6 — the qmllint gate.

Usage: qmllint-gate.py FILE.json...   (what `all_qmllint_json` writes)

qmllint cannot see the context properties main.cpp sets, so it reports every
use of them as "unqualified" and guesses wrong about a few types behind them.
Those categories are counted here and nothing more. Any other category, a
syntax error or a binding loop for instance, fails.
"""
import collections
import json
import sys

# Known, and not worth failing for. Everything not named here fails.
COUNTED = {
    "unqualified",
    "missing-property",
    "import",                     # Aloha.Media is registered from C++
    "unresolved-type",            # follows from the line above
    "id-shadows-member",
    "property-override",
    "unused-imports",
    "Quick.layout-positioning",
}

counts = collections.Counter()
failed = 0
for path in sys.argv[1:]:
    with open(path, encoding="utf-8") as handle:
        report = json.load(handle)
    for entry in report["files"]:
        name = entry["filename"]
        for warning in entry.get("warnings", []):
            kind = warning.get("id") or "syntax"
            counts[kind] += 1
            if kind not in COUNTED:
                failed += 1
                print(f"{name}:{warning.get('line', 0)}: [{kind}] {warning.get('message', '')}")

if not counts:
    # qmllint always has something to say here; silence means it did not run.
    sys.exit("qmllint reported nothing at all: did it read the files?")
for kind, number in counts.most_common():
    print(f"{number:5} {kind}{'' if kind in COUNTED else '   <- fails'}")
sys.exit(1 if failed else 0)

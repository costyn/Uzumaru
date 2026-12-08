#!/usr/bin/env python3
"""Fail if a header in src/ differs only in letter case from a header in the
Arduino core or a library (run after `pio run`, so .pio/libdeps exists).

macOS ignores case in file names: the core's `#include "Network.h"` found our
src/network.h there and broke the Show build, while Linux (CI) was fine.
"""
import pathlib
import sys

root = pathlib.Path(__file__).resolve().parent.parent
ours = {p.name for p in (root / "src").rglob("*.h")}
theirs = set()
search = [root / ".pio" / "libdeps", pathlib.Path.home() / ".platformio" / "packages"]
for base in search:
    for d in base.glob("framework-arduinoespressif32*") if base.name == "packages" else [base]:
        theirs.update(p.name for p in d.rglob("*.h"))
clashes = sorted(f"src/.../{o} vs {t}" for o in ours for t in theirs if o != t and o.lower() == t.lower())
print("\n".join(clashes) or "no header names that clash on a case-insensitive file system")
sys.exit(1 if clashes else 0)

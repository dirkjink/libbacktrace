#!/usr/bin/env python3
"""Compare public C++ observations, independently of temp paths, offsets and CRCs."""
import json
from pathlib import Path
import sys


def load(file):
    return {entry["options"][1]: entry for entry in json.loads(file.read_text())}


if len(sys.argv) not in (2, 3):
    sys.exit("python3 compare.py NEW.json [REFERENCE.json]")
new = load(Path(sys.argv[1]))
reference = load(Path(sys.argv[2]) if len(sys.argv) == 3 else Path(__file__).with_name("gcc-14.2-debian.json"))
diff = 0
for opt, current in new.items():
    expected = reference[opt]["observations"]
    actual = current["observations"]
    keys = sorted(set(expected) | set(actual))
    print(current["compiler"], opt, len(keys), "cases")
    for key in keys:
        if expected.get(key) != actual.get(key):
            diff += 1
            print(f"{key}  {expected.get(key)} -> {actual.get(key)}")
print(diff, "differences. Changes can be improvements or compiler-specific differences.")
sys.exit(1 if diff else 0)

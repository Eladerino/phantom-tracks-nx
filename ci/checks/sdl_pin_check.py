#!/usr/bin/env python3
"""The Switch SDL3 fetch stays pinned to a full commit SHA. The non-Switch
release tag is regex-enforced elsewhere and is not demanded to be hex here."""
import argparse, re, sys
from pathlib import Path

def main():
    ap = argparse.ArgumentParser(); ap.add_argument("--root", default="."); a = ap.parse_args()
    text = (Path(a.root) / "engine/third_party/CMakeLists.txt").read_text()
    m = re.search(r"devkitPro/SDL\.git\s*\n\s*GIT_TAG\s+(\S+)", text)
    if not m or not re.fullmatch(r"[0-9a-f]{40}", m.group(1)):
        print(f"BLOCKED Switch SDL3 GIT_TAG is not a full 40-hex SHA: {m.group(1) if m else 'not found'}", file=sys.stderr)
        return 1
    print(f"SDL3 Switch pin: {m.group(1)}")
    return 0

if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
"""One version everywhere it shows: both games, the gateway and the suite.

With --nacp, also the display version inside a built .nacp (libnx NacpStruct:
display_version is 16 bytes at 0x3060). CI builds in fresh directories, so it
cannot catch a stale cached label; run this locally against a real build's
NACPs as a release gate too.
"""
import argparse, re, sys
from pathlib import Path

FILES = ["games/ph/CMakeLists.txt", "games/st/CMakeLists.txt",
         "suite/switch/CMakeLists.txt", "suite/CMakeLists.txt"]

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", default=".")
    ap.add_argument("--nacp", action="append", default=[])
    a = ap.parse_args()
    root = Path(a.root)
    versions = {}
    for rel in FILES:
        m = re.search(r"project\([^)]*VERSION\s+([0-9]+\.[0-9]+\.[0-9]+)", (root / rel).read_text())
        if not m:
            print(f"BLOCKED {rel}: no project VERSION found", file=sys.stderr); return 1
        versions[rel] = m.group(1)
    if len(set(versions.values())) != 1:
        print(f"BLOCKED versions differ: {versions}", file=sys.stderr); return 1
    version = next(iter(versions.values()))
    for path in a.nacp:
        data = Path(path).read_bytes()
        got = data[0x3060:0x3070].split(b"\0")[0].decode("utf-8", "replace")
        if got != version:
            print(f"BLOCKED {path}: NACP display version {got!r}, expected {version!r}", file=sys.stderr); return 1
        print(f"{path}: NACP {got}")
    print(f"version check: {version} in {len(FILES)} projects" + (f", {len(a.nacp)} NACP(s)" if a.nacp else ""))
    return 0

if __name__ == "__main__":
    sys.exit(main())

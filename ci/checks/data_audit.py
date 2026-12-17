#!/usr/bin/env python3
"""No game data in the tree, the Switch side.

engine/tools/check_no_game_data.py covers DS formats, ROM hashes and magics
as a pre-commit guard. This adds what a Switch tree could leak: programs and keys, a recomp_generated
folder, the recompiler banner outside its two legitimate files, and any file
over 5 MB without an exact-path reason in large_files.txt.
Tracked files only (submodules are pinned upstream, not audited here).
"""
import argparse, subprocess, sys
from pathlib import Path

BANNED = {".nds", ".srl", ".sav", ".dsv", ".nro", ".nso", ".nca", ".nsp", ".xci", ".keys"}
MARKER = b"@ntr-recomp-" + b"generated"  # split so this file does not trip itself
MARKER_OK = {"engine/recompiler/include/recomp/recomp.hpp", "engine/tools/check_no_game_data.py"}
LIMIT = 5 * 1024 * 1024

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", default=".")
    a = ap.parse_args()
    root = Path(a.root).resolve()
    if (root / ".git").exists():
        out = subprocess.run(["git", "ls-files"], cwd=root, check=True, capture_output=True, text=True).stdout
        rels = [l for l in out.splitlines() if l and (root / l).is_file()]
    else:  # a temp tree in the script tests
        rels = sorted(str(p.relative_to(root)) for p in root.rglob("*") if p.is_file())
    large = {}
    lf = root / "ci/checks/large_files.txt"
    if lf.exists():
        for line in lf.read_text().splitlines():
            line = line.strip()
            if line and not line.startswith("#"):
                path, _, reason = line.partition(" ")
                large[path] = reason.strip()
    problems = []
    for rel in rels:
        p = root / rel
        if p.suffix.lower() in BANNED:
            problems.append(f"{rel}: banned extension {p.suffix}")
        if "recomp_generated" in Path(rel).parts:
            problems.append(f"{rel}: recomp_generated must never be tracked")
        size = p.stat().st_size
        if size > LIMIT and not large.get(rel):
            problems.append(f"{rel}: {size} bytes, over 5 MB with no exact-path reason in ci/checks/large_files.txt")
        if MARKER in p.read_bytes():
            if p.suffix in (".c", ".h") or rel not in MARKER_OK:
                problems.append(f"{rel}: recompiler-generated banner")
    for x in problems:
        print("BLOCKED", x, file=sys.stderr)
    if problems:
        return 1
    print(f"data audit: {len(rels)} tracked file(s) clean")
    return 0

if __name__ == "__main__":
    sys.exit(main())

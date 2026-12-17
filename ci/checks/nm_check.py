#!/usr/bin/env python3
"""Backstop to compile_commands_check.py: no defined GLRenderer or
ComputeRenderer symbol in the built archives (mangled substring)."""
import argparse, subprocess, sys

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--nm", default="nm"); ap.add_argument("archives", nargs="+")
    a = ap.parse_args()
    bad = []
    for arc in a.archives:
        out = subprocess.run([a.nm, "-C", "--defined-only", arc], capture_output=True, text=True)
        if out.returncode != 0:
            print(f"BLOCKED nm failed on {arc}: {out.stderr.strip()}", file=sys.stderr); return 1
        for line in out.stdout.splitlines():
            if "GLRenderer" in line or "ComputeRenderer" in line:
                bad.append(f"{arc}: {line.strip()}")
    for x in bad: print("BLOCKED", x, file=sys.stderr)
    if bad: return 1
    print(f"nm check: {len(a.archives)} archive(s), no defined GLRenderer/ComputeRenderer")
    return 0

if __name__ == "__main__":
    sys.exit(main())

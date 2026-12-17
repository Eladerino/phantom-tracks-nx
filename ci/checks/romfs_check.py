#!/usr/bin/env python3
"""A zero-game gateway romfs is exactly the font and the four scenes."""
import argparse, sys
from pathlib import Path

def main():
    ap = argparse.ArgumentParser(); ap.add_argument("romfs"); a = ap.parse_args()
    names = sorted(p.name for p in Path(a.romfs).iterdir() if p.is_file())
    want = ["Inter-Bold.ttf", "scene_ph.qoi", "scene_st.qoi", "title_ph.qoi", "title_st.qoi"]
    if names != want:
        print(f"BLOCKED romfs {names}, expected {want}", file=sys.stderr); return 1
    print("romfs check: exactly 5 files, no games")
    return 0

if __name__ == "__main__":
    sys.exit(main())

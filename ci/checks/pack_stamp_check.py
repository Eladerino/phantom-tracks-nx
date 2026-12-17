#!/usr/bin/env python3
"""pack.cmake's stamp path, which a zero-game gateway never exercises.

Runs it in a temp folder with dummy byte files standing in for the games and
asserts the romfs names plus each stamp's SHA-256 and label lines. The dummy
files are not programs, are never packed into a gateway and never uploaded.
"""
import argparse, hashlib, subprocess, sys, tempfile
from pathlib import Path

def main():
    ap = argparse.ArgumentParser(); ap.add_argument("--root", default="."); a = ap.parse_args()
    root = Path(a.root).resolve()
    with tempfile.TemporaryDirectory() as td:
        td = Path(td)
        dummies = {}
        for g in ("ph", "st"):
            dummies[g] = td / f"dummy-{g}.bin"
            dummies[g].write_bytes(f"not a program: {g}\n".encode() * 16)
        subprocess.run(["cmake",
                        f"-DROMFS={td}/romfs",
                        f"-DFONT={root}/engine/frontend/res/fonts/Inter-Bold.ttf",
                        f"-DSCENES={root}/suite/switch/res",
                        f"-DPH_NRO={dummies['ph']}", f"-DST_NRO={dummies['st']}",
                        "-DPH_LABEL=v0.0.0-ci", "-DST_LABEL=v0.0.0-ci",
                        "-P", str(root / "suite/switch/pack.cmake")], check=True)
        names = sorted(p.name for p in (td / "romfs").iterdir())
        want = ["Inter-Bold.ttf", "ph.nro", "ph.txt", "scene_ph.qoi", "scene_st.qoi",
                "st.nro", "st.txt", "title_ph.qoi", "title_st.qoi"]
        if names != want:
            print(f"BLOCKED romfs {names}, expected {want}", file=sys.stderr); return 1
        for g in ("ph", "st"):
            sha, label = (td / f"romfs/{g}.txt").read_text().splitlines()
            if sha != hashlib.sha256(dummies[g].read_bytes()).hexdigest() or label != "v0.0.0-ci":
                print(f"BLOCKED {g}.txt: {sha} {label}", file=sys.stderr); return 1
    print("pack stamp check: 9 romfs names, both stamps exact")
    return 0

if __name__ == "__main__":
    sys.exit(main())

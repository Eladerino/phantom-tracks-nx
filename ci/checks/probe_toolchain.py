#!/usr/bin/env python3
"""What the pinned devkitPro container actually holds, before anything builds.

No installs and no updates: a digest pin plus floating package installs is
not a pin. If this fails, the toolchain needs a decision (newer image,
recorded official install, or a custom image), not a silent float.
"""
import os, re, shutil, subprocess, sys
from pathlib import Path

def main():
    dkp = Path(os.environ.get("DEVKITPRO", "/opt/devkitpro"))
    print(f"DEVKITPRO={dkp}")
    problems = []
    for tool in ("cmake", "ninja", "git", "python3"):
        if not shutil.which(tool):
            problems.append(f"MISSING {tool}")
    for rel in ("cmake/Switch.cmake", "tools/bin/elf2nro", "tools/bin/nacptool",
                "portlibs/switch/include/GLES3/gl3.h"):
        if not (dkp / rel).exists():
            problems.append(f"MISSING {dkp / rel}")
    if not (dkp / "portlibs/switch/include/deko3d.h").exists() and not (dkp / "libnx/include/deko3d.h").exists():
        problems.append("MISSING deko3d.h (looked in portlibs and libnx)")
    def show(cmd):
        r = subprocess.run(cmd, capture_output=True, text=True)
        print((r.stdout or r.stderr).splitlines()[0] if (r.stdout or r.stderr) else f"{cmd[0]}: nothing")
        return r.stdout
    out = show(["cmake", "--version"]) if shutil.which("cmake") else ""
    m = re.search(r"version (\d+)\.(\d+)", out)
    if m and (int(m.group(1)), int(m.group(2))) < (3, 28):
        problems.append("TOO OLD cmake (the games need 3.28 or newer)")
    for cmd in (["ninja", "--version"], ["python3", "--version"],
                [str(dkp / "devkitA64/bin/aarch64-none-elf-gcc"), "--version"]):
        if shutil.which(cmd[0]) or Path(cmd[0]).exists():
            show(cmd)
    if shutil.which("dkp-pacman"):
        print(subprocess.run(["dkp-pacman", "-Q"], capture_output=True, text=True).stdout)
    else:
        print("no dkp-pacman on PATH")
    for p in problems:
        print(p)
    if problems:
        print("toolchain probe FAILED: stop for a toolchain decision, do not install or update here")
        return 1
    print("toolchain probe: ok")
    return 0

if __name__ == "__main__":
    sys.exit(main())

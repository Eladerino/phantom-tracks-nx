#!/usr/bin/env python3
"""The Switch build must not compile melonDS's GL/Compute renderer, or any
recompiled game C. Reads compile_commands.json, not file existence (configure
writes patched GL sources into the build folder without compiling them).
Allowed and expected: gl_present.cpp (the Mesa GLES presenter), the layer
jobs interface, texfilter, uam and deko3d. This is not a "no GL" claim.
"""
import argparse, fnmatch, json, sys
from pathlib import Path

DENY = {"GPU_OpenGL.cpp", "GPU2D_OpenGL.cpp", "GPU3D_OpenGL.cpp", "GPU3D_Compute.cpp",
        "GPU3D_TexcacheOpenGL.cpp", "OpenGLSupport.cpp", "glad.c", "gl_between.cpp"}

def main():
    ap = argparse.ArgumentParser(); ap.add_argument("commands"); a = ap.parse_args()
    entries = json.loads(Path(a.commands).read_text())
    problems = []
    for e in entries:
        f = e.get("file", "")
        name = Path(f).name
        if name in DENY:
            problems.append(f"{f}: GL/Compute renderer source in the Switch build")
        if "recomp_generated" in Path(f).parts or name == "func_table.c" or fnmatch.fnmatch(name, "funcs_*.c"):
            problems.append(f"{f}: recompiled game C in a ROM-free build")
    for x in problems: print("BLOCKED", x, file=sys.stderr)
    if problems: return 1
    print(f"compile commands: {len(entries)} entries, no GL/Compute renderer, no recompiled game C")
    return 0

if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
"""One game, Switch, ROM-free: the runtime and the program's own sources.

Runs inside the pinned devkitPro container in CI, and as-is on a dev machine.
  python3 ci/checks/switch_compile.py ph|st [build folder]
NTR_CI_SDL_SOURCE may point at an existing SDL3 checkout (a dev machine
avoiding the fetch); CI leaves it unset and fetches the pinned SHA.
"""
import os, subprocess, sys
from pathlib import Path

def run(cmd):
    print("+", " ".join(cmd), flush=True)
    subprocess.run(cmd, check=True)

def main():
    g = sys.argv[1]
    build = sys.argv[2] if len(sys.argv) > 2 else f"build-ci/{g}"
    dkp = os.environ.get("DEVKITPRO", "/opt/devkitpro")
    extra = []
    if os.environ.get("NTR_CI_SDL_SOURCE"):
        extra.append(f"-DFETCHCONTENT_SOURCE_DIR_SDL3={os.environ['NTR_CI_SDL_SOURCE']}")
    if os.environ.get("NTR_CI_NINJA"):
        extra.append(f"-DCMAKE_MAKE_PROGRAM={os.environ['NTR_CI_NINJA']}")
    run(["cmake", "-S", f"games/{g}", "-B", build, "-G", "Ninja",
         f"-DCMAKE_TOOLCHAIN_FILE={dkp}/cmake/Switch.cmake",
         "-DCMAKE_BUILD_TYPE=RelWithDebInfo", "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON",
         "-DPH_SWITCH=ON", "-DNTR_SWITCH_COMPILE_ONLY=ON", "-DFFCC_BUILD_TESTS=OFF", *extra])
    run([sys.executable, "ci/checks/compile_commands_check.py", f"{build}/compile_commands.json"])
    run(["cmake", "--build", build, "--target", "ntr_runtime", f"{g}-recomp",
         "--parallel", os.environ.get("NTR_CI_JOBS", "4")])
    archives = [str(p) for p in Path(build).rglob("*.a") if p.name in ("libntr_runtime.a", "libmelonds_core.a")]
    if not archives:
        print(f"no runtime archives found under {build}", file=sys.stderr); return 1
    run([sys.executable, "ci/checks/nm_check.py", "--nm",
         f"{dkp}/devkitA64/bin/aarch64-none-elf-nm", *sorted(archives)])
    print(f"switch compile {g}: compiles (not hardware evidence)")
    return 0

if __name__ == "__main__":
    sys.exit(main())

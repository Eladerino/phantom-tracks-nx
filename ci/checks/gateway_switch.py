#!/usr/bin/env python3
"""The gateway with zero games: real elf2nro, nacptool, romfs and icon path.

The program it makes is checked here and thrown away; nothing is uploaded.
"""
import os, subprocess, sys

def run(cmd):
    print("+", " ".join(cmd), flush=True)
    subprocess.run(cmd, check=True)

def main():
    build = sys.argv[1] if len(sys.argv) > 1 else "build-ci/gateway"
    dkp = os.environ.get("DEVKITPRO", "/opt/devkitpro")
    extra = [f"-DCMAKE_MAKE_PROGRAM={os.environ['NTR_CI_NINJA']}"] if os.environ.get("NTR_CI_NINJA") else []
    run(["cmake", "-S", "suite/switch", "-B", build, "-G", "Ninja",
         f"-DCMAKE_TOOLCHAIN_FILE={dkp}/cmake/Switch.cmake",
         "-DCMAKE_BUILD_TYPE=Release", *extra])
    run(["cmake", "--build", build, "--parallel", os.environ.get("NTR_CI_JOBS", "4")])
    run([sys.executable, "ci/checks/romfs_check.py", f"{build}/romfs"])
    run([sys.executable, "ci/checks/version_check.py", "--nacp", f"{build}/phantom-tracks.nacp"])
    print("gateway zero games: packages (not hardware evidence)")
    return 0

if __name__ == "__main__":
    sys.exit(main())

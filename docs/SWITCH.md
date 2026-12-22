# Phantom Tracks on Nintendo Switch

This repository is the Switch fork of
[dguillot-gh/phantom-tracks](https://github.com/dguillot-gh/phantom-tracks).
It adds a deko3d renderer, Switch input and presentation, and a gateway
in `suite/switch/` that picks between Phantom Hourglass and Spirit
Tracks. The upstream README and documentation still describe the shared
engine and the PC and Android builds.

`main` is development source, not a release. A build from it should not
be treated as hardware verified or as a performance claim unless a
release says so.

> **No game data is included.** Each game is built from your own dump.
> The generated C and any NRO built from it contain recompiled game code,
> so keep them private and do not commit or share them.

## Building from a fresh clone

You need git, CMake, Ninja, a host C and C++ toolchain, devkitPro with
the Switch development packages and switch-mesa, and your own supported
dump of each game you want to build. Supported dumps are checked by the
project scripts against each game's `scripts/game.json`.

1. Get the melonDS and rcheevos submodules:

   ```text
   git submodule update --init -- engine/third_party/melonDS engine/third_party/rcheevos
   ```

2. Generate each game's C on the host from your own dump:

   ```text
   python3 games/ph/scripts/build.py build --rom "/path/to/your Phantom Hourglass dump.nds" --generate-only
   python3 games/st/scripts/build.py build --rom "/path/to/your Spirit Tracks dump.nds" --generate-only
   ```

   This leaves a `recomp_generated` folder in each game's host build
   directory (for example `games/ph/build/linux-release/recomp_generated`
   on Linux). Regenerate it after pulling changes to the recompiler,
   a game's config, or its hooks. Stale generated C can build while
   quietly missing new hooks.

3. Build each game for Switch. `DEVKITPRO` must point at your devkitPro
   installation. SDL3 for Switch is fetched at configure time at the
   commit pinned in `engine/third_party/CMakeLists.txt`.

   ```text
   cmake -S games/ph -B build/switch-ph -G Ninja \
     -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/Switch.cmake \
     -DCMAKE_BUILD_TYPE=RelWithDebInfo \
     -DCMAKE_C_FLAGS_RELWITHDEBINFO="-O2 -DNDEBUG" \
     -DCMAKE_CXX_FLAGS_RELWITHDEBINFO="-O2 -DNDEBUG" \
     -DPH_SWITCH=ON -DPH_GLES_SHADERS=OFF -DFFCC_BUILD_TESTS=OFF \
     -DPH_CLI_PRESET=switch \
     -DPH_GENERATED_DIR=$PWD/games/ph/build/linux-release/recomp_generated
   cmake --build build/switch-ph
   ```

   Spirit Tracks is the same shape with `games/st`, `build/switch-st`,
   `ST_CLI_PRESET=switch`, and `ST_GENERATED_DIR`. `PH_SWITCH` turns the
   Switch build on for both games; the name is from when Phantom
   Hourglass was the only one. Use your host build directory in the
   generated path if it is not `linux-release`.

4. Build the gateway, which packs the two game programs, the font, and
   the picker art into one NRO:

   ```text
   cmake -S suite/switch -B build/gateway-switch -G Ninja \
     -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/Switch.cmake \
     -DCMAKE_BUILD_TYPE=Release \
     -DPH_NRO=$PWD/build/switch-ph/frontend/ph-recomp.nro \
     -DST_NRO=$PWD/build/switch-st/frontend/st-recomp.nro \
     -DPH_LABEL=v0.2.0 -DST_LABEL=v0.2.0
   cmake --build build/gateway-switch
   ```

   A game left out of the gateway configure is shown as not in the build.
   Without the Switch toolchain, `suite/switch` builds its PC tests.

## Card layout

The gateway unpacks each game program under `sdmc:/switch/phantom-tracks/`
and keeps each game's own files apart:

```text
sdmc:/switch/phantom-tracks.nro   the gateway
sdmc:/switch/phantom-tracks/      unpacked programs, stamps, options
sdmc:/switch/ph-recomp/rom/       your Phantom Hourglass dump
sdmc:/switch/ph-recomp/data/      settings, saves, states
sdmc:/switch/st-recomp/rom/       your Spirit Tracks dump
sdmc:/switch/st-recomp/data/      settings, saves, states
```

The picker looks for the usual ROM name first, then any `.nds` in the
game's `rom` folder whose header has that game's code. Updating means
replacing the gateway NRO and merging folders, never deleting a game's
folder first: saves, states, and settings live there.

## Art and music

The picker scenes, titles, and icons are original art drawn by
`suite/switch/tools/gen_scenes.py`. Picker music and sounds are made at
runtime from the player's own ROM; no game audio is in this repository.

## License

GPL-3.0 ([LICENSE](../LICENSE)). Third-party parts keep their own
notices, including the vendored UAM shader compiler in
`engine/runtime/third_party/uam/` and the fonts in
`engine/frontend/res/fonts/`. See [NOTICE.md](../NOTICE.md) and each
game's NOTICE file.

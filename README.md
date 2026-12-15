# Phantom Tracks NX

Native Nintendo Switch port of the Phantom Tracks project: native
ports of the two Nintendo DS Zelda games, **The Legend of Zelda:
Phantom Hourglass** and **The Legend of Zelda: Spirit Tracks**, built
on one shared engine. Each game's ARM9 code is statically recompiled
to C and compiled ahead of time instead of emulated; the rest of the
DS comes from [melonDS](https://github.com/melonDS-emu/melonDS). This
repository is the Switch fork of the upstream project,
[dguillot-gh/phantom-tracks](https://github.com/dguillot-gh/phantom-tracks).

**What runs on Switch today:** Phantom Hourglass, at a full 60 fps at
1x and 2x internal resolution at stock clocks (v0.2.0). Spirit Tracks
is part of the upstream project and of this repo's scope, but there
is no Spirit Tracks build for Switch yet; it is not included in this
port today.

Phantom Tracks - Discord - https://discord.gg/DAjg98HDd

> **No game data is included.** Each game is built from your own
> dump. The downloads contain only the program. If you build a game
> yourself, please don't share what you make: that game folder
> contains the game.

## The games

| Game / App | Where | Switch |
|---|---|---|
| **Phantom Tracks** (Universal Suite) | upstream `suite/` (PC and Android) | Not on Switch: the Switch build has no launcher |
| Phantom Hourglass | upstream `games/ph/` (PC and Android) | **Yes: this repo, v0.2.0** |
| Spirit Tracks | upstream `games/st/` (PC and Android) | Not yet: upstream scope only, no Switch build |

Upstream, the **Phantom Tracks** suite runs both games from one
launcher while keeping each game optional, its saves/states isolated
under `games/ph/` and `games/st/`, and its runtime in a separate
process. Standalone per-game builds remain supported. None of that
launcher ships on Switch: this fork is a single-game homebrew build
you launch from a forwarder tile, described below.

## Status on Switch

It boots and plays on real hardware. The renderer is the deko3d GPU
renderer, at 2x internal resolution by default (1x to 4x selectable;
a 3x step is offered and was not measured), with the software
renderer kept as a fallback and a menu choice. A fresh install starts
on the GPU renderer. Finished frames are drawn by a Mesa GLES
presenter (OpenGL ES 3.2) running on its own presenter thread, which
is what holds the game at 60 fps at 1x and 2x. It runs at stock
clocks (1020/384/1331 MHz): the forwarder title
(`054918A52C8D1000`) is not in any sys-clk boost list, so no
overclock applies.

Playable, early, and not yet played from start to finish. The
furthest any test session has got is the opening through Mercay
Island; later areas are little tested, so expect bugs.

### Performance

Measured on a real Switch at stock clocks, as medians over long
captured sessions on the Mercay Island gameplay route. The frame
budget is 16.71 ms per frame at 59.83 Hz.

| Internal resolution | Mercay Island (median) | Notes |
|---|---|---|
| 1x | 59.7 fps | Before the presenter thread: 48.6 fps |
| 2x | 59.7 to 59.8 fps | The default |
| 4x | about 35 fps | GPU-bound; see Known limitations |

Presentation runs on a dedicated presenter thread with one frame in
flight, and the GPU fence wait lives on that thread: the emulation
thread's presentation cost is 0.04 ms per frame at 1x (it was about
3.7 ms per frame before the presenter thread). At 4x the frame time
is accounted for end to end: GPU render, dominated by the final
composite pass, plus the pipeline wait it causes. 60 fps at 4x is
not reached and not claimed. Treat Mercay Island as the measured
case, not a promise for the whole game.

## Installing on Switch

You need a modded Switch running Atmosphère, and your own clean USA
dump of Phantom Hourglass. Supported dumps are listed by SHA-1 in
the [upstream README](https://github.com/dguillot-gh/phantom-tracks).

1. Copy the build into `sdmc:/switch/ph-recomp/` (layout below).
2. Put your dump at `sdmc:/switch/ph-recomp/rom/azee.nds`, that
   exact file name. The name is the game's own header code: AZEE is
   the USA release of Phantom Hourglass (AZEP is Europe). The loader
   keeps and looks up the ROM by that code, so the file name doubles
   as the region check. The code can fall back to `rom/azep.nds`
   when `azee.nds` is absent, but that path has never been booted on
   Switch and is not supported by this release.
3. Launch from the Phantom Hourglass forwarder tile (titleId
   `054918A52C8D1000`), not through hbmenu title takeover.
4. If the game closes straight back to the HOME menu, look at
   `sdmc:/switch/ph-recomp/stderr.log`: startup errors are written
   there, and the usual cause is a missing or unrecognised dump.

```
sdmc:/switch/ph-recomp/
  ph-recomp.nro          (the game)
  ph-recomp.nacp         (title metadata, staged alongside the NRO)
  rom/azee.nds           (your clean USA dump, exact name)
  data/settings.ini      (written when a setting changes, and on Quit)
  data/saves/azee.sav    (512 KB flash save)
  data/states/           (save states + resume state, created by the game)
  data/screenshots/      (screenshots, created by the game)
  stderr.log             (startup + probe log, overwritten every boot)
```

Updating: copy the new build over your existing
`sdmc:/switch/ph-recomp/` folder, merging (do not delete the folder
first). Your saves, save states and settings are preserved;
installing the NRO never touches `data/`. Your existing settings.ini
is respected; the defaults below apply to fresh installs, or if you
delete settings.ini.

The v0.2.0 release provides the Switch build as a downloadable
NRO. The NRO contains no game data: it still needs your own dump
at `rom/azee.nds`, as laid out above. You can also build it
yourself from your own dump (see Building on Switch below).

## Building on Switch

There is no one-click Switch builder yet. The build is two stages:
the PC side recompiles your dump to C, then devkitPro compiles that C
for the Switch.

1. **Generate the C** (PC, from `games/ph`):
   ```sh
   python3 scripts/build.py build --rom "/path/to/your dump.nds" --generate-only
   ```
   This leaves `func_table.c` and the `funcs_*.c` shards in the host
   build's `recomp_generated/` folder (`build/release/recomp_generated/`
   with the default preset; unverified since the build CLI moved).
2. **Build for Switch** (devkitA64 with `switch-dev`, `switch-cmake`,
   `switch-mesa` and `switch-libdrm_nouveau`, and `DEVKITPRO` set,
   which the `switch` preset requires):
   ```sh
   cmake --preset switch -DPH_ROM="/path/to/your dump.nds" -DPH_GENERATED_DIR=<path to recomp_generated>
   cmake --build --preset switch
   ```
   SDL3 comes from devkitPro's `switch-sdl-3.4` branch, fetched at
   configure time.
3. **Output:** `ph-recomp.nro` and `ph-recomp.nacp` in the Switch
   build's `frontend/` folder. Copy both to `sdmc:/switch/ph-recomp/`.

Run step 1 again after any change to the hook sites
(`frontend/config/azee/hooks.txt`, `functions.txt`, `regions.txt`).
The Switch build links the generated C as it is and never runs the
recompiler, so a stale `recomp_generated/` ships the old hooks
without any error.

## Playing on Switch

The gamepad is the controller, and touch play works as on the DS:
a finger on the touchscreen (handheld) or the gamepad cursor
(docked) is the stylus.

Button actions are on by default, and the face buttons are
contextual rather than single-purpose: A interacts (talk, look, pick
up, throw), attacks in front of Link, and turns the pages of a
message; A with the stick rolls; B swings the sword (B with Up a
long slash, Y with B, or X alone, a spin attack). Where Link cannot
move (the game's screens, a conversation, the map), the same buttons
drive a pointer on the touch screen instead: A touches there, B goes
back. The stick moves Link (hold Y to walk), and the D-pad keeps
the DS's own binds (Up is the map, Left the menu, Right the items,
Down the map).

Blowing into the microphone is synthetic on Switch: hold R3 for
generated noise, or push the right stick right for the bundled blow
sample.

ZL swaps the shown screen (Touch and Top) and ZR toggles both
screens stacked. Both fire when pressed past halfway.

### The touch cursor

| Input | Does |
|---|---|
| Finger on the touchscreen (handheld) | The stylus at that spot, bottom screen only |
| L3 (menu closed) | Turns the touch cursor on or off |
| Left stick, cursor on | Moves the cursor (about half a second across the screen at full tilt) |
| A, cursor on | Taps at the cursor |
| R3, cursor on | Recentres the cursor |

While the cursor is on, the pad acts as a mouse: the DS buttons,
the right stick functions and R3 blow are off, and ZL and ZR still
work. The gyro also aims the cursor (`gyro` in settings.ini).

### Right stick (menu closed, cursor off)

| Input | Does |
|---|---|
| Up, held | Fast-forward (unpaced, no sound) |
| Down | Screenshot, to `data/screenshots/` |
| Left, held | Closes the DS lid until you let go |
| Right, held | Blows the bundled microphone sample |

The stick reads its strongest direction only, past 0.6, so a
diagonal picks one and a light bump picks none.

### The overlay menu

Press Select and Start (- and +) together, in either order. A lone
press waits 150 ms for the other half before it reaches the game,
so opening the menu never pauses the game or opens the Collection.

| Input | Menu |
|---|---|
| D-pad up / down | Rows, slots (States) or trophies (Trophies) |
| D-pad left / right | Changes the row; moves the slot; changes the Trophies filter |
| A | Steps the row's choice; loads the chosen slot (States) |
| B | Closes the menu |
| L3 | Next page: Settings, States, Trophies |
| R3 | Saves a state to the chosen slot (States only) |
| Finger tap | Taps whatever is under it. The Trophies Reset and Prev / Next buttons and the States Save / Load buttons are touch only |

The **Buttons** category holds the controls rows: Button actions,
Controls (Auto / Controller / Touch), a Nintendo or Xbox layout
preset, per-button remapping, and a reset. The Dev category shows
only with `dev=1` in settings.ini. Save states have no pad shortcut
outside the menu.

## Settings and defaults

A fresh install (no settings.ini) starts with:

- Internal resolution **2x**
- The **GPU renderer** from first boot
- FPS counter **on**, in the top-left corner
- Picture **stretched** to fill the window
- **Smooth** 3D texture filtering
- Both 3D fixes on (fewer seams, stable textures)

Settings are written to settings.ini at the moment a change is
applied, from every place a setting can change (the menu, the pad
choices, the stick mode, the ZL/ZR screen toggles), and again when
the game exits through its Quit option.
Closing the game from the HOME menu loses nothing: a HOME close
runs no shutdown code, so the game does not rely on an exit-time
save.

Settings live in `data/settings.ini`, a few `key=value` lines:

| Key | Default on Switch | What it does |
|---|---|---|
| `renderer` | `gpu` | The deko3d GPU renderer. `software` is the fallback; a saved `compute` line also lands on software on Switch. |
| `deko_scale` | `2` | Internal resolution, 1 to 4. 1x and 2x hold 60 fps on the measured route; 4x is about 35 fps. |
| `present_thread` | `1` | Present finished frames on the presenter thread. Set to `0` for the old serial path. |
| `fps` | `1` | Show the FPS counter. |
| `fps_corner` | `0` | The counter's corner: 0 top left, 1 top right, 2 bottom left, 3 bottom right. |
| `stretch` | `1` | Stretch the picture to fill the window (off: the DS's shape, with bars). |
| `textures` | `1` | 3D texture filtering: 0 the DS's pixels, 1 smooth, 2 sharp, 3 xBR. |
| `fixes` | `3` | 3D fixes bitmask: 1 fewer seams, 2 stable textures. 3 is both. |
| `gyro` | `1` | Aim the touch cursor with the controller's gyro while the cursor is on. No menu row; settings.ini only. |
| `stick` | `1` | The left stick moves Link (Analog); `0` makes it the D-pad. |
| `interpolate` | `0` | Blends the game's 30 fps 3D to 60 fps, one frame of latency. No menu row. |

The diagnostic keys (`frame_time`, `gx_probe` and friends) are off
by default and stay off; they are measurement toggles for
development sessions, not player settings.

Each boot writes `sdmc:/switch/ph-recomp/stderr.log`, truncated on
every boot. Found a bug? Open an issue and include where (Switch),
your settings.ini contents, your dump (USA clean, or what you used),
what happened, and stderr.log pulled off the card before you launch
the game again. Please don't attach your ROM or any game files.

## Known limitations

- **Phantom Hourglass only.** This Switch build plays Phantom
  Hourglass. Spirit Tracks is upstream's second game and this
  project's scope, but no Spirit Tracks Switch build exists yet.
- **4x runs at about 35 fps.** The frame time there is accounted for
  end to end (GPU render, dominated by the final composite pass,
  plus the pipeline wait it causes), but reducing it is a project of
  its own and has not been done. 1x and 2x are the 60 fps settings.
- **Later areas of the game remain little tested.** The opening
  through Mercay Island is the well-trodden route; expect bugs
  further in. The game has not been played from start to finish on
  this port.
- **No real blow puzzle has been played through yet** on the
  microphone fast path. Its code paths are verified, and it falls
  back safely when it does not match, but the puzzle itself is
  untested.
- **No launcher on Switch.** Upstream's universal launcher, its
  Controls tab, and the Android on-screen controls editor are
  PC/Android surfaces; the Switch build has no launcher. Remapping
  on Switch lives in the menu's Buttons page.
- **The upstream "Phantom Tracks" restructure is not merged.** This
  fork last synced with upstream before the suite restructure.
  Merging that restructure is a project of its own. One small
  upstream fix (a debug-overlay pause lock) was reviewed and is a
  candidate for a later manual port; there is no evidence it affects
  the Switch build.
- **ARM7 JIT: not shipped.** A JIT build exists experimentally; it
  is off by default, unflown, and no speedup factor is claimed for
  it.

## The repository

```
engine/        what both games share: the runtime, the recompiler, melonDS and the other third-party code,
               the shared frontend files, the build CLI, tools and tests
games/ph/      Phantom Hourglass: its game.json, recompiler configs, game code (ph_*), tests, docs;
               the Switch frontend lives in games/ph/frontend (the switch CMake preset)
games/st/      Spirit Tracks: the same for Spirit Tracks (st_*); no Switch target yet
docs/          the plan that brought the two projects together (ENGINE-PLAN.md)
```

This tree is at the fork's last upstream sync (before the suite
restructure), so there is no `suite/` folder here yet; upstream's
universal launcher lives in the upstream repository. The upstream
PC and Android documentation (features, the launcher, building,
controls, testing) is in the
[upstream README](https://github.com/dguillot-gh/phantom-tracks).

## License

GPL-3.0 ([LICENSE](LICENSE)). Each game's NOTICE.md lists the third-party code and where its parts came from.

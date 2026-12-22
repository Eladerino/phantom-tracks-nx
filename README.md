# Phantom Tracks

Native ports of the two Nintendo DS Zelda games, **The Legend of Zelda: Phantom Hourglass** and **The Legend of
Zelda: Spirit Tracks**, to Windows and Android (Linux: a test build), on one shared engine. Each game's ARM9 code is
statically recompiled to C and compiled ahead of time instead of emulated; the rest of the DS comes from
[melonDS](https://github.com/melonDS-emu/melonDS).

**Download:** the latest [release](https://github.com/dguillot-gh/phantom-tracks/releases/latest):
`PhantomTracks.exe` (Windows), `PhantomTracks-x86_64.AppImage` (Linux) or `PhantomTracks.apk` (Android). How to
install, and how to start a game straight from a shortcut or a frontend: [suite/README.md](suite/README.md).

Phantom Tracks - Discord - https://discord.gg/DAjg98HDd

> **No game data is included.** Each game is built from your own dump, on your own PC or phone. The downloads contain
> only the program. If you build a game yourself, please don't share what you make: that game folder and APK contain
> the game.

## Nintendo Switch

This fork adds the Nintendo Switch port: a deko3d renderer, Switch input and presentation, and one combined gateway that picks between the two games. Switch releases are combined only, with no standalone Switch programs.

A fan-made port. You need your own copy of the game, dumped from a cartridge you own. No game files are included or provided.

### Install and update

**Spirit Tracks needs the USA (Rev 0 / 1.0) dump.** USA 1.1 and Europe dumps are not supported in this build, and neither is a Europe dump of Phantom Hourglass. The gateway checks the dump when you pick a game and says which one it found and which one it needs.

Extract a release zip at the root of the microSD card, merging folders. The gateway is `switch/phantom-tracks.nro`; dumps go in `switch/ph-recomp/rom/` and `switch/st-recomp/rom/`. The two game folders hold data only: dumps, saves, states, settings, and caches. Updating means replacing the NRO and merging folders, never deleting a game folder first.

### Controls and layouts

The Switch build's content matches upstream Phantom Tracks through `810597e` (suite-v0.1.2), plus the Switch layer. Dan's cinema bars and depth of field (#276) need the PC renderer, so they are left out of the Switch build.

Hold L3 toggles the minimap (#259); tap L3 keeps the screen swap and map peek, and R3 pressed while L3 is held down cancels the wait.

The #260 launcher fix covers duplicate pads in the PC launcher's control remapping. The Switch gateway has no remapping and a fixed Nintendo layout, so that bug cannot happen there, and the only #260 piece running on Switch is the bug report listing every connected pad.

Touch, Top, and Both layouts are selectable.

Single, One camera, and widescreen are not available in the Switch build yet. Saved Single, One camera, or widescreen settings are kept but ignored on Switch, so a copied settings file still boots to a working picture. Some PC and Android enhancements are inactive on Switch, including Single minimap, widescreen, veil, and iris effects, so #247 and #230 bring no claimable Single, widescreen, veil, or iris benefit here yet.

### Menu

On Switch the menu (Select + Start) is built from each game's own menu pieces, read from your dump when the game starts. Phantom Hourglass uses its item screen's gold panel and banner, the pause screen's gold plaque for the chosen row, its green scrolls for the tabs and Ciela's speech bubble for the help. Spirit Tracks uses the options board's wood and slots, the letter list's bars for the rows, the menu's tab pills and the depot's name plate. None of these pictures are in this repository. If a dump is missing any of them, the menu draws its own look instead.

### Trophies

Spirit Tracks trophies are not in yet. Optional Phantom Hourglass trophy icons can be supplied by the player: https://eladerino.github.io/phantom-tracks-nx/trophy-icons/

`main` is development source. Building from a fresh clone, the card layout, and what must stay private are in [docs/SWITCH.md](docs/SWITCH.md). The rest of this README is the upstream project.

## The games

**Phantom Tracks** runs both games from one launcher, on Windows, Linux and Android. Each game is optional, and
each keeps its own saves and save states (under `games/ph/` and `games/st/` in the data folder).

| Game | Code | Docs |
|---|---|---|
| Phantom Hourglass | [`games/ph`](games/ph/) | [games/ph/README.md](games/ph/README.md) |
| Spirit Tracks | [`games/st`](games/st/) | [games/st/README.md](games/st/README.md) |
| The launcher | [`suite`](suite/) | [suite/README.md](suite/README.md) |

**The standalone apps are retired.** Phantom Hourglass and Spirit Tracks no longer get their own app; their last
releases are [Phantom Hourglass v0.5.3](https://github.com/dguillot-gh/phantom-tracks/releases/tag/ph-v0.5.3) and
[Spirit Tracks v0.6.3](https://github.com/dguillot-gh/phantom-tracks/releases/tag/st-v0.6.3). To bring your ROM,
saves and settings over, see "Coming from the standalone apps?" in the
[v0.1.0 release notes](https://github.com/dguillot-gh/phantom-tracks/releases/tag/suite-v0.1.0).

## Controls

What the keyboard, mouse and gamepad do on PC, in both games: [docs/CONTROLS.md](docs/CONTROLS.md).

## The repository

```
engine/        what both games share: the runtime, the recompiler, melonDS and the other third-party code, the
               program's shared frontend files (renderer, menu, input, launcher), the shared Android :engine
               library module (engine/android/), the build CLI, tools and tests
games/ph/      Phantom Hourglass: its game.json, recompiler configs, game code (ph_*), thin Android app (:app), tests, docs
games/st/      Spirit Tracks: the same for Spirit Tracks (st_*)
suite/         Phantom Tracks universal launcher (PC & Android), bundling both games optionally with isolated data
docs/          the controls (CONTROLS.md) and the plan that brought the two projects together (ENGINE-PLAN.md)
```

Build a game from its folder (the engine comes along):

```text
python3 games/ph/scripts/build.py build --rom "/path/to/your dump.nds" --tests
python3 games/st/scripts/build.py build --rom "/path/to/your dump.nds" --tests
```

or with CMake directly: `cmake --preset release` in `games/ph` or `games/st`.

## Credits

The people behind Phantom Tracks, the earlier work it grew from, and its open source parts are listed in
[CREDITS.md](CREDITS.md), and on the launcher's About page.

## License

GPL-3.0 ([LICENSE](LICENSE)). Each game's NOTICE.md lists the third-party code and where its parts came from.

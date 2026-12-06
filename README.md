# 2020 Super Baseball (Neo Geo CD) static recompilation

Exploratory project to statically recompile *2020 Super Baseball* (SNK, Neo Geo CD, 1995) for
native Linux and Windows, for RecompLauncher. Requires your own disc image (`.chd` or `.cue`/`.bin`);
**no game data is in this repository**, and nothing derived from it (recompiled C, entry lists,
extracted files, screenshots) is ever committed.

## Goals
- Native Linux and Windows builds, installed and started from RecompLauncher.
- Any window size or display, from a Steam Deck to 4K; aspect-correct scaling with no forced
  integer steps.
- 120/144 Hz output: the game still ticks at the Neo Geo's 59.19 Hz, with in-between frames
  drawn by interpolating sprites (see `docs/feasibility.md`, "Frame rate").
- A sharper picture than the original 320x224: higher internal resolution for scaled sprites,
  plus filters.
- Xbox and PlayStation controllers, and keyboard; the mouse for menus.
- Achievements: our own set (the game has none), reported to RecompLauncher.

## Status
Phase 1 done (`docs/ROADMAP.md`): the recompiled program boots, plays its attract mode and plays a
game, headless, on [neogeorecomp](https://github.com/sp00nznet/neogeorecomp) (MIT) with our Neo Geo
CD board and high-level BIOS (`patches/`). No system files are needed. Every recompiled block
checks out against the interpreter (`--verify`, 0 mismatches, equal cycle counts). Sound effects
play; CD-audio music is phase 2, and the window, controllers and scaling are phase 3.

## Getting started (Linux)
Needs git, CMake 3.20+, Ninja or make, a C/C++ compiler and Python 3.
```
scripts/setup.sh                                   # neogeorecomp v0.2.0 + our patches
python3 tools/extract_disc.py "/path/to/2020 Super Baseball (JP).chd" --out game
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DSB2020_GAME_DIR=game
cmake --build build
build/sb2020 --game-path game --headless --frames 900 --screenshot 899:captures/title.png
```
`extract_disc.py` takes a `.chd`, a `.cue` with its `.bin`, or an `.iso` of the data track, and
checks every file against the known release. Useful runtime options: `--input tests/play.txt`
(scripted buttons), `--verify`, `--interp`, `--memcard FILE`, `--country 0|1|2`, `--wav FILE`;
`--help` lists the rest. The window build needs SDL; it is headless-only until phase 3.

## Layout
- `src/`       - the game (`main.c`) and the generator (`recomp_main.c`)
- `patches/`   - our changes to neogeorecomp (Neo Geo CD board, high-level BIOS) and to Musashi
- `scripts/`   - `setup.sh`: fetches neogeorecomp at the pinned revision and applies the patches
- `tests/`     - input scripts for headless runs
- `docs/`      - `ROADMAP.md` (goals and phases), `feasibility.md` (the analysis)
- `tools/`     - `extract_disc.py` (the disc's files out of a CHD/CUE/ISO),
                 `find_code.py` (68000 code discovery; needs `capstone`)
- `third_party/` - neogeorecomp, cloned by `setup.sh` (gitignored)
- `game/`      - your extracted disc files (gitignored, copyrighted)

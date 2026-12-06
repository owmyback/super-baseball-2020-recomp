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
Phases 1 and 2 done (`docs/ROADMAP.md`). The recompiled program boots, plays its attract mode and
plays a game, headless, on [neogeorecomp](https://github.com/sp00nznet/neogeorecomp) (MIT) with our
Neo Geo CD board and high-level BIOS (`patches/`). Sound is complete: the YM2610 (effects, voices)
and the CD-audio music, streamed from your disc image. No system files are needed. Every recompiled
block checks out against the interpreter (`--verify`, 0 mismatches, equal cycle counts). Next: the
window, controllers and scaling (phase 3).

## Getting started (Linux)
Needs git, CMake 3.20+, Ninja or make, and a C/C++ compiler.
```
scripts/setup.sh                       # neogeorecomp v0.2.0 + our patches, libchdr
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DSB2020_DISC="/path/to/2020 Super Baseball (JP).chd"
cmake --build build
build/sb2020 --disc "/path/to/2020 Super Baseball (JP).chd" --headless --frames 900 --screenshot 899:captures/title.png
```
The disc image can be a `.chd`, a `.cue` with its `.bin` file(s), or an `.iso` of the data track
(no music then). The build recompiles the program from it, and the game reads its files and music
from it at run time; a build refuses a disc whose program is not the one it was made from.
`build/sb2020_disc IMAGE` lists the audio tracks (`--wav N OUT` writes one out).
`tools/extract_disc.py IMAGE --out game` (Python 3) extracts and SHA-1-checks the data files, for
`-DSB2020_GAME_DIR=game` and `--game-path game` instead.

Useful runtime options: `--input tests/play.txt` (scripted buttons), `--verify`, `--interp`,
`--memcard FILE`, `--country 0|1|2`, `--wav FILE`; `--help` lists the rest. Set `NG_CDDA_LOG=1` to
see the music requests. The window build needs SDL; it is headless-only until phase 3.

## Layout
- `src/`       - the game (`main.c`), the generator (`recomp_main.c`), the disc reader (`disc.c`:
                 CHD via libchdr, CUE/BIN, ISO) and its tool (`disc_tool.c`)
- `patches/`   - our changes to neogeorecomp (Neo Geo CD board, high-level BIOS, CD audio) and to
                 Musashi
- `scripts/`   - `setup.sh`: fetches neogeorecomp and libchdr at pinned revisions, applies patches
- `tests/`     - input scripts for headless runs
- `docs/`      - `ROADMAP.md` (goals and phases), `feasibility.md` (the analysis)
- `tools/`     - `extract_disc.py` (the data files out of a CHD/CUE/ISO, SHA-1 checked),
                 `find_code.py` (68000 code discovery; needs `capstone`)
- `third_party/` - neogeorecomp and libchdr, fetched by `setup.sh` (gitignored)
- `game/`      - extracted disc files, if you use them (gitignored, copyrighted)

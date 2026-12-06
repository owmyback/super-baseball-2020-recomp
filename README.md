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
- Xbox and PlayStation controllers, and keyboard and mouse.
- Achievements: our own set (the game has none), reported to RecompLauncher.

## Status
Feasibility done (`docs/feasibility.md`): the disc's program is ~25K 68000 instructions with no
overlays, no self-modifying code, no raster effects, and 9 BIOS calls.
[neogeorecomp](https://github.com/sp00nznet/neogeorecomp) (MIT) recompiles it as it is: 26.5K
instructions, and the C compiles. Next (`docs/ROADMAP.md`, phase 1): its runtime gets the Neo Geo
CD board and a high-level BIOS, to boot to the title screen.

## Layout
- `docs/`      - `ROADMAP.md` (goals and phases), `feasibility.md` (the analysis)
- `tools/`     - our helper scripts: `chd_extract_data.py` (data track out of a CHD),
                 `find_code.py` (68000 code discovery; needs `capstone`)
- `third_party/` - upstream clones such as neogeorecomp (gitignored)
- `game/`      - your extracted disc files (gitignored, copyrighted)

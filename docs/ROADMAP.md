# Roadmap

## Goals
- Native **Linux and Windows** builds, installed and started from RecompLauncher.
- **Any screen size and resolution**: aspect-correct scaling to any window, from a Steam Deck to 4K,
  windowed or full screen.
- **120/144 Hz**: the game ticks at 59.19 Hz; in-between frames come from sprite interpolation.
- **A sharper picture** than 320x224: shrunk sprites drawn with true scaling at a higher internal
  resolution, plus filters.
- **Xbox and PlayStation controllers, keyboard and mouse.**
- **Achievements**: our own set (the game has none), reported to RecompLauncher.

## Phase 0 - feasibility (done, 2026-12-06)
- `docs/feasibility.md`: Neo Geo CD disc; ~25K 68000 instructions; no overlays, self-modifying code
  or raster effects; 9 BIOS calls; CD audio through the Z80's `$FEF8` hand-off.
- neogeorecomp (`af96b2b`, v0.2.0, MIT) tried on `030_P1.PRG` in its raw-image mode, seeded with
  the 3 vectors and 4 header entries:
  - 44 ms; 3,093 routines, 6,164 dispatch entries; 26,563 unique instructions in the code region
    (+568 harmless guesses in data). It covers all 6 indirect sites `tools/find_code.py` left open;
    only 3 of our 19,812 addresses are missing from it (the interpreter fallback catches those).
  - The 8 generated files compile with `gcc -O2` in ~5 s (~3.6 MB of code).
  - Its runtime is the MVS board and runs the real MVS BIOS, so the CD board and a high-level BIOS
    are ours to add.

## Phase 1 - boot to the title screen (headless)
neogeorecomp pinned in `third_party/` (`scripts/setup.sh` clones it), our changes as `patches/`.
- **Neo Geo CD board** in the runtime: 2 MB program RAM at `$000000` (no P ROM, no banking, vectors
  in RAM); sprite, fix and PCM RAM filled from the disc files; Z80 RAM from `SOUND3.Z80`; 8 KB
  memory card at `$800000`; interrupt levels swapped (VBlank = 2, timer = 1; acks unchanged).
- **High-level BIOS** as native dispatch entries at `$C00438-$C00570` (table in feasibility.md):
  each does its work and returns like `rts`. Boot: load the IPL.TXT files, set BIOS RAM
  (`$10FD80..`), call USER with its requests; `SYSTEM_IO` reads inputs and the `$FEF8` CDDA pair.
  Reads of BIOS ROM bytes the game makes (`$C00400`, `$C0044C`) get plausible values.
- **Sprite shrink table**: no `000-lo.lo` from the player. Generate it (the
  [L0 ROM](https://wiki.neogeodev.org/index.php/L0_ROM) layout is documented, the values aren't),
  then check it against the real one where a tester has it.
- Done when: `--headless --screenshot` shows the title; `--interp` and native frames match;
  `--verify` reports 0 mismatches over attract mode; a profile pass leaves 0 interpreted instructions.

## Phase 2 - sound
Z80 driver in RAM (no banking) + ymfm (FM, SSG, ADPCM from `J_030.PCM`); CD audio: the 39 tracks
from the disc, played on the `$FEF8` command/track pairs (play, loop, pause, resume).

## Phase 3 - platform (SDL3)
- Window: any size, aspect-correct (4:3 by default; stretch as an option), full screen, HiDPI, VRR.
- Input: SDL3 gamepads (Xbox, PlayStation, Switch Pro; hot-plug, two players), keyboard, mouse;
  remapping; on-screen prompts in the pad's own glyphs.
- Settings file (`settings.ini`) shared with RecompLauncher's settings; logs; saves (memory card).

## Phase 4 - renderer
- A frame renderer from the sprite list (SCB1-4, fix map, palettes), GPU-drawn, pixel-identical to
  the scanline renderer at 1x (golden tests from headless runs).
- Higher internal resolution: shrunk sprites with true scaling instead of dropped lines; sharp
  bilinear, CRT and smoothing filters.

## Phase 5 - 120/144 Hz
Keep the last two game frames, draw in-betweens at the display's rate by interpolating each sprite
chain's x/y/shrink; snap on tile changes, jumps and slot reuse; per-scene rules where heuristics
fail. A setting: off (59.19/60) or on (display rate). Adds about one game frame of latency.

## Phase 6 - achievements
- Map the game's RAM: teams, score, innings, outs, batting/pitching events, game modes, money.
- Our own achievement set (titles, descriptions, conditions), checked once per game frame.
- RecompLauncher's Recomp Achievements channel (`RL_SESSION`; spec: elripalda/RecompAchievements
  `docs/SPEC.md` v1), the same way Backbreaker's runtime does it; an in-game list and pop-up as
  options.

## Phase 7 - release
- Installer: `.chd` or `.cue`/`.bin` (libchdr), verified against the file SHA1s, extracted,
  CD audio converted; recompile and build on the player's machine, as Backbreaker does.
- `recomplauncher.json` with `inputs[].formats` for `.chd` and `.cue`; settings, saves, folders.
- Linux AppImage and Windows zip; CI for both.

## Later / open
- Widescreen (sprites parked off-screen, 320-wide culling, 40-column fix layer): per-scene patches.
- What the mouse does beyond menus and the settings overlay.
- Whether the CD-board support goes upstream to neogeorecomp.

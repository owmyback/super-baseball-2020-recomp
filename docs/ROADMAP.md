# Roadmap

## Goals
- Native **Linux and Windows** builds, installed and started from RecompLauncher.
- **Any screen size and resolution**: aspect-correct scaling to any window, from a Steam Deck to 4K,
  windowed or full screen.
- **120/144 Hz**: the game ticks at 59.19 Hz; in-between frames come from sprite interpolation.
- **A sharper picture** than 320x224: shrunk sprites drawn with true scaling at a higher internal
  resolution, plus filters.
- **Xbox and PlayStation controllers and keyboard; the mouse for menus.**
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

## Phase 1 - boot to the title screen, headless (done, 2026-12-06)
neogeorecomp pinned in `third_party/` by `scripts/setup.sh`, our changes in `patches/`:
- **Neo Geo CD board** (`ng_main_cd`): IPL.TXT loader; 2 MB program RAM at `$000000` holding the
  vectors and work RAM; sprite, fix, PCM and Z80 RAM from the disc's files; 8 KB memory card at
  `$800000` (odd bytes); VBlank on IRQ2 and the timer on IRQ1; latch bits that swap in system ROM
  data do nothing.
- **High-level BIOS** (`src/cdbios.c`): native entries at the jump table addresses, checked before
  recompiled code and kept out of `--verify`. Boot, SYSTEM_INT1, SYSTEM_RETURN, SYSTEM_IO (pads,
  repeat, Start into PLAYER_START), CREDIT_CHECK and CREDIT_DOWN (home system: no credits), CARD
  (its own 8 KB layout, saved with `--memcard`), CARD_ERROR, FIX_CLEAR, VIDEOEN; other entries log
  once and return. The stand-in ROM image at `$C00000` says "home system" to code that reads it.
- **L0 shrink table** generated, byte-identical to `000-lo.lo` (CRC32 `5a86cff2`): no system files
  needed.
- **Generator** `ng_recomp_main_cd` (program RAM as the one region; vectors and header entries as
  seeds) and our `CMakeLists.txt`, which recompiles at build time from `SB2020_GAME_DIR`.
- **Cycle accuracy**: MULU/MULS cost 38+2n on a 68000, and `Scc Dn` 6 when true. The emitter
  charged neither, and Musashi missed one bit pair on positive MULS operands (manual: 17-bit source).
  Fixed in both, and `--verify` now totals native against interpreted cycles: equal.

Results:
- Attract mode (intro, title, demos) and Start -> mode select -> team select -> a game, all
  headless. The disc's `.SPR` files are in C ROM order as expected.
- `--verify`: 3.36M blocks over 93 s of play, 0 mismatches, cycles equal; 0 interpreted
  instructions and 0 uncovered entry points, so no profile seeds are needed yet.
- `--interp` and native give identical frames (30 s of attract compared).
- 93 s of play runs in 1.7 s headless (3.2 s with `--verify`).
- Sound effects and voices (YM2610 FM/ADPCM) already play; the music is CD audio (phase 2).

## Phase 2 - sound
The Z80 driver, ymfm and PCM RAM already work (phase 1). Left: CD audio, the 39 tracks from the
disc, played on the `$FEF8` command/track pairs (play, loop, pause, resume); the extractor decodes
the CHD's FLAC hunks, and `.cue`/`.bin` audio tracks.

## Phase 3 - platform (SDL3)
- Window: any size, aspect-correct (4:3 by default; stretch as an option), full screen, HiDPI, VRR.
- Input: SDL3 gamepads (Xbox, PlayStation, Switch Pro; hot-plug, two players), keyboard;
  remapping; on-screen prompts in the pad's own glyphs. The mouse drives menus (ours, and the
  settings overlay), not the game itself (decided 2026-12-06).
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
- Whether the CD-board support goes upstream to neogeorecomp.

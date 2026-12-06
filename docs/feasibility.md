# Feasibility analysis - 2026-12-06

Game: **2020 Super Baseball**, Neo Geo CD, Japan (SNK, NGH 030, disc mastered 1995-02-07).
Image: `2020 Super Baseball (JP).chd` (user's own dump; no game data in this repository).

## Verdict
**Feasible, and a much smaller job than Backbreaker.** The program is ~25K 68000
instructions (Backbreaker: 2.2M PowerPC), it is a near-straight cartridge conversion with
no overlays or mid-game loading, no self-modifying code, no raster effects, and it uses only
9 BIOS entry points. The runtime is a 2D sprite chip, a Z80 + YM2610, and CD audio, not a GPU.

**"High FPS" needs care.** Performance is a non-issue: the whole game will use a sliver of one
core. But the game logic, animation and physics advance once per Neo Geo frame (59.19 Hz).
60 Hz with low latency comes for free. Anything smoother than 60 (120/144 Hz) means
interpolating sprites between game frames. That is possible here, because every frame is a
plain sprite list with no mid-frame tricks, but it is an experimental feature built on
heuristics, not something the recompilation gives by itself. See "Frame rate" below.

## Disc
- CHD v5, codecs `cdlz`/`cdzl`/`cdfl`; data SHA1 (compression-independent, header `rawsha1`):
  `be422bcf06e29f9c99c71628766673b104f18913`
- Track 1: MODE1, 3,687 sectors -> ISO9660 (volume "2020 SUPER BASE BALL", prepared on MacTOPiX).
- Tracks 2-40: 39 CD-DA tracks, ~36.4 min: the music.
- `tools/extract_disc.py` reads the CHD (map + LZMA/zlib hunks; it skips the FLAC audio), a
  `.cue`/`.bin` or an `.iso`, and writes the files IPL.TXT lists, checked against the SHA-1s below.
  The game itself reads the image, audio included, through `src/disc.c` (libchdr).

| File | Size | What it is | IPL.TXT target |
|---|---|---|---|
| `030_P1.PRG` | 512 KB | 68000 program + data | program RAM @ 0 |
| `030_C1..C4.SPR` | 4 x 1 MB | sprite tiles (C ROM layout; each tile row's 4 bytes are bitplanes 1, 0, 3, 2) | sprite RAM banks 0-3 |
| `030_S1.FIX` | 128 KB | fix-layer tiles (= S ROM) | fix RAM |
| `J_030.PCM` | 1 MB | ADPCM samples (= V ROM) | PCM RAM |
| `SOUND3.Z80` | 65,200 B | Z80 sound driver (CD-specific) | Z80 RAM |
| `IPL.TXT`, `ABS/BIB/CPY.TXT` | tiny | load list, legal text | - |

Everything is loaded once at boot (5.96 MB; ~40 s on the 1x drive). The program never calls
the BIOS file loaders (`$C00552`/`$C00564`), so there is no loading during play. A recompiled build
loads instantly.

SHA1s of the extracted files (for install-time verification of BIN/CUE or CHD input):
```
bb1341b2ff99bf2492d659f0445afeac29a8201d  030_P1.PRG
2a52b73b3422e28b9480da3d38bba7377b177a1c  030_C1.SPR
d5a523aebd9c0ce2729f770c601f52cb5f831cb7  030_C2.SPR
04bf0cb85894deabd27bd5677a58b757524a9d13  030_C3.SPR
bf0b121670df23f2cc64302d9f215e7c81187bbb  030_C4.SPR
8c09bc3e6c62e0f7c9557c1e10c901be325bae7f  030_S1.FIX
cd1206b7190e543f31eb878f645f3be841c5a4ed  J_030.PCM
a3a1e5e6c90491bfb55da20bfb0f7c6cd3ef3310  SOUND3.Z80
```

## Program (`030_P1.PRG`)
- Standard header: `NEO-GEO`, NGH `0x0030`, size `0x80000`, backup RAM ptr `0x100000`/`0x1000`,
  USER `0xA08`, PLAYER_START `0x80A`, DEMO_END `0x808`, COIN_SOUND `0x800`. Header byte `$107` = `0`.
- Vectors: level 2 (VBlank on the CD) -> `0x8DA`, acks with `#4`; level 1 (timer) -> `0x998`,
  only acks with `#2`. All `REG_LSPCMODE` writes are `#$0600`: **the timer IRQ is never enabled,
  so there are no raster effects** and a whole-frame renderer is exact.
- Layout: code in `0x00000-0x1FFFF` plus a 65-instruction CD patch at `0x7D760-0x7D872`;
  `0x20000-0x7FFFF` is data (sprite layouts, animation, tables, text) and `0xFF` padding.
- Globals are `a5`-relative (`a5 = 0x108000`); hardware is reached mostly through address
  registers (`a6 = 0x3C0002` for the video chip).

### Code discovery (`tools/find_code.py`, capstone, 68000 mode)
Fixpoint walk from vectors and header entries. It follows direct branches and calls, PC-relative
pointer tables before `jsr/jmp (An)`, `jmp tbl(pc,dn)` tables of `bra.w`, and `move.l #imm` code
pointers. It also harvests aligned longs that point into the code region. Each candidate is
trial-walked and rolled back if it decodes junk.
- Reached: **19,812 instructions, 77 KB, 1,103 entry points**; 0 decode failures on trusted paths.
  ~280 `rts` words in the code region are still unreached -> estimated **24-26K instructions** total.
- Tables: 5 `bra.w` tables + 7 pointer tables (150 entries).
- 6 unresolved indirect sites:
  - `0xAD0`, `0xAEC`, `0xB08`: the main loop's state pointer and two object/task lists in work RAM
    (`0x1001C8`, `0x1000C8`; function at +0, link at +4). Their targets are stored with
    `move.l #label,(An)`, which the immediate harvest covers. One state target is the BIOS
    (`move.l #$C00444,(a4)`), so the dispatcher must route BIOS addresses to the HLE.
  - `0xDD4C`, `0xDD9A`: `lea tbl(pc),a1` / `movea.l (a1,d0.w),a1` / `jsr (a1)`. Resolvable;
    the tool does not handle this form yet.
  - `0x28878`: a harvest false positive inside data.
- Hazards checked: **no writes into the program image, no return-address tricks (inline data
  after `jsr`), no `stop`/`trap`/`tas`/`movep`/`chk`**; `move #$2000,sr` once. Unusual but simple:
  `abcd`/`sbcd` (28), `divu` (14).

### Frame structure
```
0xACA: loop { call *state; } until (flag $7FF0(a5) bit 7)   <- set from the VBlank IRQ
       run task list @0x1001C8; run task list @0x1000C8; call 0x7F40; goto 0xA48
VBlank @0x8DA: watchdog, SYSTEM_IO (inputs + CDDA), copy inputs, 0xC94, 0x56EA, ack
```
The state function runs a CPU-speed-dependent number of times per frame. The runtime should
charge approximate 68000 cycles per block and raise VBlank every ~203K cycles (12 MHz / 59.19 Hz),
so that loop behaves as on hardware (RNG and idle work included). Yield points at known spin
loops are the cheaper alternative.

### BIOS surface (byte scan of the whole PRG for `jsr/jmp $C0xxxx`; names per neogeodev)
| Address | Name | Sites |
|---|---|---|
| `$C00438` | SYSTEM_INT1 (BIOS VBlank, when the BIOS owns the frame) | 1 |
| `$C00444` | SYSTEM_RETURN | 2 (+1 as a state pointer) |
| `$C0044A` | SYSTEM_IO (inputs; also collects CDDA commands) | 1 |
| `$C00450` / `$C00456` | CREDIT_CHECK / CREDIT_DOWN | 4 / 1 |
| `$C00468` / `$C0046E` | CARD / CARD_ERROR (memory-card saves) | 2 / 1 |
| `$C004C2` | FIX_CLEAR | 1 |
| `$C00570` | BIOSF_VIDEOEN (CD: enable/disable layers, `d0` = 4 or 7) | 5 |

Plus the boot path: load the IPL.TXT files, fill BIOS RAM (`0x10FD80..` system mode, country,
`BIOS_P1STATUS`, `BIOS_USER_REQUEST`/`MODE`, start flags) and call USER. A high-level BIOS (HLE)
covers all of it; no BIOS file from the user is needed.

### Other hardware the runtime must provide
- LSPC: VRAM (SCB1-4, fix map), auto-animation, sprite shrink, palette RAM (`0x400000`), IRQ ack.
- Sound: `REG_SOUND` (`0x320000`) to the Z80 running `SOUND3.Z80`; YM2610 FM/SSG/ADPCM-A/B.
- **CD audio:** header byte `$107` = 0 selects the "Z80 RAM" method. The driver drops
  command/track pairs at Z80 `$FEF8`/`$FEF9` (3 + 3 write sites found), and SYSTEM_IO picks them
  up. The HLE reads them there and plays the matching track.
- Memory card at `0x8010xx` (saves), watchdog `0x300001`, system latches `0x3A00xx`, inputs.
- `0xD00010`/`0xD00046` (MVS backup RAM): cartridge leftovers, likely behind an MVS check.

## Prior art
- [`neogeorecomp`](https://github.com/sp00nznet/neogeorecomp) (MIT, v0.2.0 alpha): a 68000->C
  static recompiler + runtime for **MVS/AES carts**. One C function per entry point, dispatcher
  with return addresses on the emulated stack, Musashi interpreter fallback, superzazu/z80,
  ymfm for the YM2610, scanline LSPC renderer. It needs the real MVS BIOS (no HLE), and it says
  nothing about the Neo Geo CD, CD-DA or frame interpolation. Games built on it: Neo Drift Out
  and Metal Slug (both alpha, early stages playable per their READMEs). Not yet tested by us.
- Its component choices (Musashi, superzazu/z80, ymfm: all MIT/BSD) suit this project either way.

## Proposed architecture
1. **Installer:** libchdr (BSD-3) for CHD (and plain BIN/CUE). Verify the file SHA1s above,
   extract the files, convert the 39 CD-DA tracks to FLAC/Opus, run the recompiler, build.
2. **Recompiler:** 68000 -> C, either `neogeorecomp`'s or our own. Config: entry points from the
   discovery tool plus a profiling pass; the Musashi fallback logs any address it has to interpret.
3. **Runtime:** Neo Geo CD memory map (program in RAM at 0), BIOS HLE (table above), LSPC
   renderer, Z80 core + ymfm, CD-DA player, memory-card file, SDL input/audio/video, cycle-budget
   VBlank.

## Frame rate (the "high FPS" question)
- **Native 60:** the game ticks once per frame at 59.19 Hz. It can run at that rate with VRR, or
  at exactly 60 Hz (1.4% faster), with no emulation delay. Slowdown the hardware has can be kept
  (cycle-accurate budget) or offered as an off switch.
- **Above 60 (interpolation):** with no raster effects, each frame is fully described by the
  sprite table (position, height, shrink, tiles), the fix layer and palettes. A renderer can keep
  the last two game frames and draw in-betweens by interpolating each sprite chain's x/y/shrink,
  snapping when a slot's tiles change or it jumps. Cost: about one game frame of added latency,
  and per-game tuning where the heuristics fail (slot reuse, wraparound at x = 512). Treat it as
  an experimental setting after the game is complete.
- **Sharper picture:** the art is 320x224 pixels. Real gains come from filters and integer
  scaling, and from drawing shrunken sprites with true scaling at higher internal resolution
  instead of the hardware's line dropping. Widescreen needs game-specific patches (sprites parked
  off-screen, 320-wide culling, a 40-column fix layer). It's a stretch goal.

## Risks / open questions
- `neogeorecomp`'s fitness: MVS-only and alpha. It needs the CD memory map and a BIOS HLE before it
  can boot this disc; check its output on `030_P1.PRG` before committing to it.
- Reference behaviour: compare against MAME's `neocd` driver, which needs the user's own Neo Geo CD
  BIOS for testing only (never shipped).
- RecompLauncher manifest: the schema's `inputs[].formats` takes several file formats per
  input (`{"type": "file", "extensions": ["chd"]}`, `{"type": "file", "extensions": ["cue"]}`).
  Its checks (`iso9660`, `crc32` dumps) don't cover CHD, and a CHD's file hash varies with
  compression, so our installer verifies the disc itself (the extracted-file SHA1s above, or
  the CHD header's `rawsha1`) and reports a wrong disc through `exit_codes`.
- The ~5K instructions still unreached: expect a few more data-pointer tables (profiling pass +
  interpreter fallback covers them).

## Decisions - 2026-12-06
- Try `neogeorecomp` first (cloned at `af96b2b`, v0.2.0: builds on Linux with gcc, conformance
  59/60 as documented). Our changes to it go in `patches/`, as Backbreaker did with XenonRecomp.
- Targets: Linux + Windows; any screen size and resolution; 120/144 Hz (sprite interpolation);
  a sharper picture; Xbox and PlayStation controllers, keyboard and mouse; achievements
  (our own set, reported to RecompLauncher). `docs/ROADMAP.md` has the phases and the
  neogeorecomp trial's results.
- Platform layer: SDL3 (neogeorecomp uses SDL2; this machine has only SDL3).

## Next steps
1. Run neogeorecomp's recompiler on `030_P1.PRG`, and compare its entry points with
   `tools/find_code.py`.
2. Boot to the title screen: BIOS HLE boot path + LSPC renderer + palette, no sound.
3. Z80 + ymfm, then the `$FEF8` CD-DA hand-off; then input, memory card, the timing model.
4. Installer + `recomplauncher.json`; then the 60 Hz / interpolation experiments.

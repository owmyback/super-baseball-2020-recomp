# The release

What players download holds no part of the game: the game is built on their PC from their own
disc image, the first time they start it. Each release is one program, `super-baseball-2020-recomp`
(`installer/main.c`), with a bundle beside it: the runtime as static libraries (the kit), and a C
compiler and linker to build the game with.

| File | What it is |
|---|---|
| `super-baseball-2020-recomp-VER-linux-x86_64.AppImage` | Linux, x86-64, glibc 2.35 or newer (current SteamOS, Ubuntu 22.04+, Debian 12+, Fedora, Arch) |
| `super-baseball-2020-recomp-VER-linux-x86_64.tar.xz` | the AppImage's folder, unpacked: run `AppRun` |
| `super-baseball-2020-recomp-VER-windows-x64.zip` | Windows 10 (1903) or 11, x64: run `super-baseball-2020-recomp.exe` |

Each has `recomplauncher.json` at its top, so RecompLauncher installs it as it is, and
`README.txt`, `LICENSE.txt` (GPL-3.0-or-later) and `NOTICES.txt`. Beside them each release has
`third-party-sources.tar.xz` (`packaging/sources.sh`): the source of libfuse (LGPL-2.1), which the
AppImage runtime is built with and no distribution keeps. Its name says "source", so a launcher
never takes it for the game.

## What the program does
```
super-baseball-2020-recomp [IMAGE] [game options]          plays (builds first, if needed)
super-baseball-2020-recomp --prepare [--disc=IMAGE] [--progress] [-j N]
super-baseball-2020-recomp --check IMAGE
```
Its options: `--data=DIR`, `--bundle=DIR`, `--version`, `--help`; other options go to the game
(`--help-game` lists them). A file dropped on it is `IMAGE`.

**The build** (`--prepare`, or a first Play):
1. Checks the image: a `.chd`, or a `.cue` with its `.bin` files, or an `.iso` (no music). Every
   file the disc's `IPL.TXT` loads, and `IPL.TXT`, must have the SHA-1 of 2020 Super Baseball
   (Japan); `tools/extract_disc.py` has the same list. Another program file is another game
   (exit 5); another data file, a damaged image (exit 6).
2. Keeps the image in `DATA/build/disc/` (a hard link where it can, else a copy), as
   `sb2020.chd`, or `sb2020.cue` with its tracks renamed `sb2020-NN.bin` and the sheet rewritten
   to match, or `sb2020.iso`. The game reads its files and music from it as it plays, so the
   original can be moved or deleted.
3. Recompiles the program into C: the program runs itself with `--recompile`, which is
   neogeorecomp's generator (`ng_recomp_main_cd`), into 8 files and a table.
4. Compiles those 9 files at once (one per processor, `-j`) and links them with the kit, using
   the bundled clang and lld. On Linux they're given `LD_LIBRARY_PATH=<bundle>/toolchain/lib`
   for their own libraries, and the game is linked against the bundle's sysroot, so it needs
   only glibc 2.35 and the system's graphics and sound (SDL3 is linked in).
5. Writes `build.txt` (the bundle's `VERSION`) last; removes the generated C and the objects.

A few seconds on a 16-thread desktop PC (3 s). A build that already matches the
bundle says `Already built`. A new release has another `VERSION`, so it builds again (from the
kept image: no need to ask for the disc).

**Play** starts `DATA/build/bin/sb2020` with `--disc` set to the kept image (`exec` on Linux,
a child process on Windows that the program waits for and whose exit code it returns). The game
gets the player's own folder from `RECOMPLAUNCHER_DATA` or `--data`.

**Folders.** `DATA` is `--data`, else `RECOMPLAUNCHER_DATA`, else
`~/.local/share/super-baseball-2020-recomp` (`%LOCALAPPDATA%\super-baseball-2020-recomp`).
In it: `build/` (`disc/`, `bin/`, `build.txt`, `build.log`, `.lock`), and, under RecompLauncher
or with `--data`, the game's own: `settings.ini`, `saves/`, `achievements.txt`, `screenshots/`,
`logs/`. A second `--prepare` waits for the first (`.lock`).

**Exit codes**: 0 done, 1 failed, 2 usage, 3 the image can't be read, 5 another game, 6 a
damaged image, 7 not built yet (Play with no image, or `--prepare` with neither an image nor a
kept one), 8 the build failed (`build.log` has why); otherwise the game's.

**With `--progress`** (RecompLauncher), the steps are `progress <0-1> <text>` lines on stdout, and
a wrong disc is `wrong-input game <reason>` before the exit; without it, `[NN%] text`.

## RecompLauncher
`recomplauncher.json` (checked against the launcher's schema):
- `inputs`: one, `game`, `.chd` or `.cue` (the launcher passes the `.cue`'s path). No `check`:
  the launcher can't look inside a CHD, so the program checks the disc itself.
- `prepare`: `--prepare --disc={input:game} --progress`, `keeps_copy: true` (the image is kept, so
  the launcher needn't), `done: {data}/build/build.txt`. `start`: the program, no arguments.
- `settings`: the game's `settings.ini` (language, display, sound, a few advanced ones); `saves`:
  `saves/`, `achievements.txt`, `settings.ini`; `folders`: the build, saves, logs, screenshots.
- The game: `RECOMPLAUNCHER_MODE=bigpicture` starts it full screen (not saved as the player's
  choice); `RL_SESSION` opens the achievements channel (`docs/achievements.md`).

## What the bundle holds
| | Linux | Windows |
|---|---|---|
| program | `usr/bin/super-baseball-2020-recomp` | `super-baseball-2020-recomp.exe` (GUI subsystem; a console only for a build, `--help` and the like) |
| bundle | `usr/lib/super-baseball-2020-recomp/` | `bundle/` |
| `kit/` | static libraries (the game's own code, neogeorecomp, Musashi, the Z80 and YM2610 cores, libchdr, SDL3...), headers, `share/sb2020/{compile,link}.args` | the same, built with llvm-mingw, and `sb2020-res.o` (the game's manifest) |
| `toolchain/` | clang and lld 23 (apt.llvm.org) with the libraries they load, not glibc's | llvm-mingw 20261104 (UCRT), cut down: clang, lld, the MinGW-w64 headers and libraries, compiler-rt |
| `sysroot/` | Ubuntu 22.04's glibc 2.35, kernel headers, libgcc and libstdc++ (static) | - |
| `VERSION` | a hash of all of the above and the program | the same |
| `MANIFEST.txt`, `NOTICES.txt` | every part and its version; every licence, and where its source is (Launchpad for each Ubuntu package, at its version) | the same |

Sizes, release d2581f6: the AppImage 96 MB, the tarball 66 MB (339 MB unpacked: the toolchain
281 MB, the sysroot 48 MB, the kit 8 MB); the zip 75 MB (314 MB unpacked). The game built from them
is about 10 MB.

Windows details: the program and the game have a manifest with the UTF-8 code page (so paths
with any letters work through the `A` functions and `fopen`), long paths, per-monitor DPI. Builds
run in a job object, so closing the program stops them.

## Making it
```
scripts/setup.sh
packaging/build_linux.sh       # in the build container (podman or docker); dist/*.AppImage, *.tar.xz
packaging/build_windows.sh     # on Linux, with llvm-mingw; dist/*.zip
packaging/check_kit.sh linux dist/linux/AppDir/usr/lib/super-baseball-2020-recomp
packaging/check_kit.sh windows dist/windows/super-baseball-2020-recomp-VER-windows-x64/bundle
```
- `packaging/Containerfile`: Ubuntu 22.04 with clang and lld 23, CMake, SDL3 built static, the
  AppImage runtime (pinned by SHA-256). Its tag is a hash of the file, so a change builds it again.
- `build_linux.sh` builds the kit and the program in it, runs the achievements' tests, copies the
  toolchain and sysroot, writes the manifest, notices and `VERSION`, and packs the folder
  (squashfs and the runtime; a `.tar.xz` with one top folder).
- `build_windows.sh` fetches llvm-mingw (both releases: the Linux one to cross-compile, the
  Windows one to carry; SHA-256 checked) and builds SDL3 with it (`--deps` stops there), then the
  kit and the program; Musashi's `m68kmake` runs as a native build (`packaging/host_tool.sh`).
  The zip is made the same way every time (sorted, one date).
- Both refuse to pack anything that looks like game files.
- `check_kit.sh` links the kit the way the program does, with an empty table in place of the
  generated C (no disc needed), and on Linux runs the result.
- `sources.sh` packs `third-party-sources.tar.xz` (downloads checked by SHA-256); it refuses to
  run when the Containerfile's AppImage runtime changes, until its libfuse version and
  `packaging/licenses/appimage-runtime.txt` are brought up to date.
- VERSION is `git describe` (set `SB2020_VERSION` to override).

**CI** (`.github/workflows/build.yml`): every push and pull request builds both (the container is
cached in GitHub's cache, the Windows downloads and SDL3 too), checks them (`--version`, `--help`,
a wrong file refused with `wrong-input` and exit 5, `check_kit.sh`) and keeps them 14 days as
artifacts. A `v*` tag also makes a draft release with the three files and
`third-party-sources.tar.xz`: publish it by hand.
RecompLauncher installs published releases, and each builds the game again, so tag only what
players should get.

## How it was tested
- From the CHD and from a CUE with 40 `.bin` files (the music identical, frame for frame), from
  the kept image, again ("Already built"); a file that isn't the game (exit 5), a missing one
  (exit 3).
- The AppImage's folder, as RecompLauncher runs it (`RECOMPLAUNCHER=1`, `RECOMPLAUNCHER_DATA`), in
  clean containers of Ubuntu 22.04 and 24.04, Debian 12 and 13, Fedora 45 and Arch: the build,
  "Already built", and a headless game checked against the interpreter (`--verify`, 0
  mismatches). The game it builds needs only `libc.so.6` and `libm.so.6` to start.
- The zip under Wine 11: the build (4 seconds), a headless verified game, and the achievements
  channel over a named pipe to a stand-in for the launcher.
- Not yet: a real Windows PC, a Steam Deck, RecompLauncher itself.

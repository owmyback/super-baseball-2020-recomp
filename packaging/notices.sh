#!/usr/bin/env bash
# The release's NOTICES.txt: every third-party part the bundle carries, with its licence and where
# its source is. Called by build_linux.sh (in the build container) and build_windows.sh.
#
#   packaging/notices.sh OUT linux PACKAGE...     the Ubuntu packages copied into the bundle
#   packaging/notices.sh OUT windows LLVM_MINGW_DIR TAG
set -euo pipefail
REPO=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
out=$1 system=$2
shift 2
TP=$REPO/third_party

section() { printf '\n%s\n%s\n' "================================================================================" "$1"; }
# The comment a source file starts with, for the parts whose licence is only there
leading_comment() { awk 'NR==1 && !/^\/\*/ { exit } { print } /\*\// { exit }' "$1"; }
pin() { sed -n "s/^ARG $1=//p" "$REPO/packaging/Containerfile"; }

{
    echo "2020 Super Baseball, recompiled: third-party notices"
    echo
    echo "This program and its bundle hold no game content: the game is built on your PC from your own"
    echo "disc image. They carry the parts below, each under its own licence."

    section "neogeorecomp (MIT): the Neo Geo runtime and 68000 recompiler"
    echo "https://github.com/sp00nznet/neogeorecomp $(git -C "$TP/neogeorecomp" rev-parse HEAD 2>/dev/null || echo af96b2b),"
    echo "with this project's patches (patches/ in its repository)"
    echo
    cat "$TP/neogeorecomp/LICENSE"

    section "Musashi (MIT): the 68000 interpreter, part of neogeorecomp"
    echo "https://github.com/kstenerud/Musashi, with this project's patches"
    echo
    sed -n '/^LICENSE AND COPYRIGHT/,/^AVAILABILITY/p' "$TP/neogeorecomp/ext/musashi/readme.txt" | sed '$d'

    section "z80 (MIT): the Z80 emulator, part of neogeorecomp"
    echo "https://github.com/superzazu/z80"
    echo
    cat "$TP/neogeorecomp/ext/z80/LICENSE"

    section "ymfm (BSD-3-Clause): the YM2610 sound chip, part of neogeorecomp"
    echo "https://github.com/aaronsgiles/ymfm"
    echo
    cat "$TP/neogeorecomp/ext/ymfm/LICENSE"

    section "libchdr (BSD-3-Clause): reads CHD disc images"
    echo "https://github.com/rtissera/libchdr $(git -C "$TP/libchdr" rev-parse HEAD 2>/dev/null)"
    echo
    cat "$TP/libchdr/LICENSE.txt"

    section "LZMA SDK (public domain), in libchdr"
    cat "$TP"/libchdr/deps/lzma-*/LICENSE

    section "miniz (MIT), in libchdr"
    leading_comment "$(ls "$TP"/libchdr/deps/miniz-*/miniz.h)"
    echo "miniz is distributed under the MIT licence: https://github.com/richgel999/miniz/blob/master/LICENSE"

    section "Zstandard (BSD-3-Clause), in libchdr"
    leading_comment "$(ls "$TP"/libchdr/deps/zstd-*/zstd.h)"
    echo "https://github.com/facebook/zstd/blob/dev/LICENSE"

    section "dr_flac (public domain or MIT No Attribution), in libchdr"
    sed -n '/^This software is available as a choice of the following licenses/,$p' \
        "$TP/libchdr/include/dr_libs/dr_flac.h" | sed '/^\*\//,$d'

    case $system in
    linux)
        section "SDL3 (zlib)"
        cat /usr/local/share/licenses/SDL3/SOURCE
        echo
        cat /usr/local/share/licenses/SDL3/LICENSE.txt

        section "AppImage type2 runtime (MIT)"
        echo "https://github.com/AppImage/type2-runtime $(pin APPIMAGE_RUNTIME_TAG)"

        section "Packages from Ubuntu 22.04 and apt.llvm.org"
        echo "The toolchain (clang and lld, with the libraries they load) and the sysroot the game is"
        echo "linked with (glibc, libgcc, libstdc++, the Linux headers) are these packages' files,"
        echo "unchanged. Their sources: https://packages.ubuntu.com and https://apt.llvm.org, at the"
        echo "versions below; on request, the project hands over the same sources."
        echo
        for p in "$@"; do dpkg-query -W -f='  ${Package} ${Version}\n' "$p"; done
        for p in "$@"; do
            section "$p: /usr/share/doc/$p/copyright"
            if [ -f "/usr/share/doc/$p/copyright" ]; then cat "/usr/share/doc/$p/copyright"
            else echo "(its licence is in the package it comes from; see the list above)"
            fi
        done
        ;;
    windows)
        lm=$1 tag=$2
        section "SDL3 (zlib)"
        echo "https://github.com/libsdl-org/SDL $(pin SDL3_TAG)"
        echo
        cat "$TP/downloads/src/sdl/LICENSE.txt"

        section "llvm-mingw $tag: clang, lld, compiler-rt, libc++, libunwind and MinGW-w64"
        echo "https://github.com/mstorsjo/llvm-mingw/releases/tag/$tag"
        echo
        cat "$lm/LICENSE.TXT"
        for f in "$lm"/x86_64-w64-mingw32/share/mingw32/COPYING*; do
            [ -f "$f" ] || continue
            section "MinGW-w64: $(basename "$f")"
            cat "$f"
        done
        ;;
    *) echo "unknown system: $system" >&2; exit 2 ;;
    esac
} >"$out"
